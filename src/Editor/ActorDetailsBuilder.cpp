#include "Editor/EffectListRows.h"
#include "ActorDetailsBuilder.h"
#include "Core/CollisionLayers.h"
#include "Runtime/AssetCache.h"
#include "Editor/ComponentEditing.h"
#include "Core/StarAsset.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/ActorOverrides.h"
#include "Core/SafeParse.h"
#include <filesystem>
#include <cstdio>

namespace fs = std::filesystem;

static std::string AssetDisplayName(const std::string& assetPath) {
    if (assetPath.empty()) return "None";
    return fs::path(assetPath).stem().string();
}

static LiveComponentCache& LevelComponentCache() {
    static LiveComponentCache cache;
    return cache;
}

struct ComponentRowContext {
    std::string idPrefix;
    std::string cacheKey;
    std::function<void(const std::string&, const std::string&)> writeField;
    std::function<std::string(const std::string&, const std::string&)> readCurrent;
    std::function<bool(const std::string&)> isFieldOverridden;
    std::function<void(const std::string&)> resetField;
    std::function<bool(const std::string&)> isArrayOverridden;
    std::function<void(const std::string&)> resetArray;
    std::function<void()> onEdited;
};

static void DecorateOverrideRow(PropertyRow& row, const std::function<bool()>& overridden, const std::function<void()>& reset,
                                const std::function<void()>& onEdited) {
    row.trailingLabel = "R";
    bool isOverridden = overridden();
    row.trailingColor = isOverridden ? Color{ 90, 140, 220, 255 } : Color{ 35, 35, 40, 255 };
    row.onTrailingPressed = [isOverridden, reset, onEdited](Rectangle) {
        if (!isOverridden) return;
        reset();
        if (onEdited) onEdited();
    };
}

static void AddMeshMaterialRows(ComponentDecl& comp, const ComponentRowContext& ctx, std::vector<PropertyRow>& rows) {
    std::vector<MaterialSlot> meshSlots;
    const std::string meshPath = comp.Get("Mesh");
    if (!meshPath.empty()) {
        if (const MeshSourceInfo* source = AssetCache::Get().GetMeshSource(meshPath)) meshSlots = source->materialSlots;
    }
    std::vector<std::string>& materials = comp.arrayFields["Material"];
    if (materials.size() != meshSlots.size()) materials.resize(meshSlots.size());
    if (meshSlots.empty()) {
        comp.arrayFields.erase("Material");
        return;
    }

    PropertyRow matHeader;
    matHeader.kind = PropertyRowKind::Header;
    matHeader.label = "Materials";
    if (ctx.isArrayOverridden) {
        DecorateOverrideRow(matHeader, [ctx]() { return ctx.isArrayOverridden("Material"); }, [ctx]() { ctx.resetArray("Material"); }, ctx.onEdited);
    }
    rows.push_back(matHeader);

    for (size_t i = 0; i < meshSlots.size(); i++) {
        PropertyRow matRow;
        matRow.id = ctx.idPrefix + "material:" + std::to_string(i);
        matRow.kind = PropertyRowKind::Asset;
        matRow.label = meshSlots[i].usemtlName.empty() ? ("Slot " + std::to_string(i)) : meshSlots[i].usemtlName;
        matRow.stringValue = AssetDisplayName(materials[i]);
        matRow.assetExtension = ".starmat";
        rows.push_back(matRow);
    }
}

static void AddFieldRows(const ComponentFieldDesc& f, const ComponentTypeInfo& typeInfo, ComponentDecl& comp,
                         const ComponentRowContext& ctx, std::vector<PropertyRow>& rows) {
    const auto& writeField = ctx.writeField;
    const auto& onEdited = ctx.onEdited;
    std::string fieldKey = f.key;
    std::string value = ComponentEditing::ReadField(LevelComponentCache(), ctx.cacheKey, comp, f);

    if (f.colorKeys.size() == 3) {
        PropertyRow colorRow;
        colorRow.id = ctx.idPrefix + "field:" + f.colorKeys[0];
        colorRow.kind = PropertyRowKind::Color;
        colorRow.label = f.label;
        colorRow.colorHasAlpha = false;
        int bytes[3] = { 255, 255, 255 };
        for (int c = 0; c < 3; c++) {
            for (const ComponentFieldDesc& channel : typeInfo.fields) {
                if (channel.key == f.colorKeys[c]) {
                    bytes[c] = ComponentField::ChannelToByte(SafeParse::ToFloat(ComponentEditing::ReadField(LevelComponentCache(), ctx.cacheKey, comp, channel)));
                }
            }
        }
        colorRow.colorValue = Color{ (unsigned char)bytes[0], (unsigned char)bytes[1], (unsigned char)bytes[2], 255 };
        std::vector<std::string> keys = f.colorKeys;
        colorRow.setColor = [writeField, onEdited, keys](Color picked) {
            writeField(keys[0], ComponentField::FloatStr(ComponentField::ByteToChannel(picked.r)));
            writeField(keys[1], ComponentField::FloatStr(ComponentField::ByteToChannel(picked.g)));
            writeField(keys[2], ComponentField::FloatStr(ComponentField::ByteToChannel(picked.b)));
            if (onEdited) onEdited();
        };
        rows.push_back(colorRow);
        return;
    }

    PropertyRow row;
    row.id = ctx.idPrefix + "field:" + fieldKey;
    row.label = f.label;
    switch (f.kind) {
        case ComponentFieldKind::Float:
            row.kind = PropertyRowKind::Float;
            row.floatValue = SafeParse::ToFloat(value);
            row.setFloat = [writeField, onEdited, fieldKey](float v) {
                writeField(fieldKey, ComponentField::FloatStr(v));
                if (onEdited) onEdited();
            };
            break;
        case ComponentFieldKind::Bool:
            row.kind = PropertyRowKind::Bool;
            row.boolValue = value == "true";
            row.setBool = [writeField, onEdited, fieldKey](bool v) {
                writeField(fieldKey, ComponentField::BoolStr(v));
                if (onEdited) onEdited();
            };
            break;
        case ComponentFieldKind::Enum:
            if (f.inlineEditor == "Attenuation") {
                row.kind = PropertyRowKind::Enum;
                row.stringValue = value.empty() ? std::string("None") : value;
                row.enumOptions = AttenuationDropdownOptions(value);
                row.dropdown = true;
                row.setString = [writeField, onEdited, fieldKey](const std::string& v) {
                    writeField(fieldKey, ResolveAttenuationChoice(v));
                    if (onEdited) onEdited();
                };
                rows.push_back(row);
                if (!value.empty() && value != "None") {
                    AddAttenuationSettingsRows(rows, ctx.idPrefix + "field:" + fieldKey, value, [writeField, onEdited, fieldKey](const std::string& selected) {
                        writeField(fieldKey, selected);
                        if (onEdited) onEdited();
                    });
                }
                return;
            }
            row.kind = PropertyRowKind::Enum;
            row.stringValue = value;
            row.enumOptions = ComponentField::EnumOptionsOf(f);
            row.setString = [writeField, onEdited, fieldKey](const std::string& v) {
                writeField(fieldKey, v);
                if (onEdited) onEdited();
            };
            break;
        case ComponentFieldKind::String:
            row.kind = PropertyRowKind::String;
            row.stringValue = value;
            row.setString = [writeField, onEdited, fieldKey](const std::string& v) {
                writeField(fieldKey, v);
                if (onEdited) onEdited();
            };
            break;
        case ComponentFieldKind::AssetPath:
            row.id = ctx.idPrefix + "asset:" + fieldKey;
            row.kind = PropertyRowKind::Asset;
            row.stringValue = AssetDisplayName(value);
            row.assetExtension = f.assetExtension;
            break;
        case ComponentFieldKind::LayerMask: {
            uint32_t maskValue = CollisionLayers::ParseMask(value);
            PropertyRow header;
            header.id = ctx.idPrefix + "field:" + fieldKey + ".h";
            header.kind = PropertyRowKind::Header;
            header.label = f.label;
            rows.push_back(header);
            for (int layerIndex : CollisionLayers::UsedIndices()) {
                PropertyRow layerRow;
                layerRow.id = ctx.idPrefix + "field:" + fieldKey + "." + std::to_string(layerIndex);
                layerRow.label = CollisionLayers::NameAt(layerIndex);
                layerRow.kind = PropertyRowKind::Bool;
                layerRow.boolValue = (maskValue & CollisionLayers::Bit(layerIndex)) != 0;
                layerRow.setBool = [ctx, writeField, onEdited, fieldKey, defaultMask = f.defaultValue, layerIndex](bool v) {
                    uint32_t current = CollisionLayers::ParseMask(ctx.readCurrent(fieldKey, defaultMask));
                    uint32_t next = v ? (current | CollisionLayers::Bit(layerIndex)) : (current & ~CollisionLayers::Bit(layerIndex));
                    writeField(fieldKey, CollisionLayers::MaskToString(next));
                    if (onEdited) onEdited();
                };
                rows.push_back(layerRow);
            }
            return;
        }
        case ComponentFieldKind::NameList: {
            const std::vector<std::string> items = ComponentField::SplitList(value);
            if (f.inlineEditor == "Effects") {
                AddEffectListRows(rows, ctx.idPrefix + "field:" + fieldKey, items, [writeField, onEdited, fieldKey](const std::vector<std::string>& next) {
                    writeField(fieldKey, ComponentField::JoinList(next));
                    if (onEdited) onEdited();
                });
                return;
            }
            const std::vector<std::string> available = ComponentField::EnumOptionsOf(f);
            PropertyRow header;
            header.id = ctx.idPrefix + "field:" + fieldKey + ".h";
            header.kind = PropertyRowKind::Header;
            header.label = f.label;
            rows.push_back(header);
            for (size_t i = 0; i < items.size(); i++) {
                PropertyRow item;
                item.id = ctx.idPrefix + "field:" + fieldKey + "." + std::to_string(i);
                item.label = std::to_string(i + 1);
                item.kind = PropertyRowKind::Enum;
                item.dropdown = true;
                item.stringValue = items[i];
                item.enumOptions = available;
                if (std::find(available.begin(), available.end(), items[i]) == available.end()) item.enumOptions.push_back(items[i]);
                if (i > 0) item.enumOptions.push_back("-- Move Up");
                item.enumOptions.push_back("-- Remove");
                item.setString = [writeField, onEdited, fieldKey, items, i](const std::string& v) {
                    std::vector<std::string> next = items;
                    if (v == "-- Remove") next.erase(next.begin() + (long)i);
                    else if (v == "-- Move Up") std::swap(next[i], next[i - 1]);
                    else next[i] = v;
                    writeField(fieldKey, ComponentField::JoinList(next));
                    if (onEdited) onEdited();
                };
                rows.push_back(item);
            }
            PropertyRow addRow;
            addRow.id = ctx.idPrefix + "field:" + fieldKey + ".add";
            addRow.label = "Add";
            addRow.kind = PropertyRowKind::Enum;
            addRow.dropdown = true;
            addRow.stringValue = available.empty() ? "No effects defined" : "Add effect...";
            addRow.enumOptions = available;
            addRow.setString = [writeField, onEdited, fieldKey, items](const std::string& v) {
                std::vector<std::string> next = items;
                next.push_back(v);
                writeField(fieldKey, ComponentField::JoinList(next));
                if (onEdited) onEdited();
            };
            rows.push_back(addRow);
            return;
        }
        case ComponentFieldKind::Device:
            return;
    }
    rows.push_back(row);
    rows.push_back(row);
}

static void AddComponentFieldRows(ComponentDecl& comp, const ComponentRowContext& ctx, std::vector<PropertyRow>& rows) {
    const ComponentTypeInfo* typeInfo = ComponentRegistry::Get().Find(comp.componentType);
    if (!typeInfo) return;

    for (const ComponentFieldDesc& f : typeInfo->fields) {
        if (f.visibleIf && !f.visibleIf(comp)) continue;
        if (f.hiddenInDetails) continue;
        size_t firstRow = rows.size();
        AddFieldRows(f, *typeInfo, comp, ctx, rows);
        if (!ctx.isFieldOverridden || rows.size() == firstRow) continue;

        std::vector<std::string> keys = f.colorKeys.size() == 3 ? f.colorKeys : std::vector<std::string>{ f.key };
        DecorateOverrideRow(rows[firstRow],
            [ctx, keys]() { for (const std::string& k : keys) if (ctx.isFieldOverridden(k)) return true; return false; },
            [ctx, keys]() { for (const std::string& k : keys) ctx.resetField(k); },
            ctx.onEdited);
    }

    if (comp.componentType == "MeshComponent") AddMeshMaterialRows(comp, ctx, rows);
}

static void BuildInlineComponentRows(ActorInstance& inst, std::vector<PropertyRow>& rows,
                                      const std::function<ActorInstance*()>& currentInstance,
                                      const std::function<void()>& onEdited) {
    ComponentDecl& comp = inst.component;

    PropertyRow header;
    header.kind = PropertyRowKind::Header;
    header.label = comp.componentType + " Component";
    rows.push_back(header);

    ComponentRowContext ctx;
    ctx.cacheKey = "level:" + inst.name;
    ctx.onEdited = onEdited;
    ctx.writeField = [currentInstance, cacheKey = ctx.cacheKey](const std::string& fieldKey, const std::string& value) {
        ActorInstance* i = currentInstance();
        if (!i) return;
        ComponentEditing::WriteField(LevelComponentCache(), cacheKey, i->component, fieldKey, value);
    };
    ctx.readCurrent = [currentInstance](const std::string& fieldKey, const std::string& defaultValue) {
        ActorInstance* i = currentInstance();
        return i ? i->component.Get(fieldKey, defaultValue) : defaultValue;
    };

    AddComponentFieldRows(comp, ctx, rows);
}

static const ComponentFieldDesc* FindFieldDesc(const std::string& componentType, const std::string& key) {
    const ComponentTypeInfo* info = ComponentRegistry::Get().Find(componentType);
    if (!info) return nullptr;
    for (const ComponentFieldDesc& f : info->fields) {
        if (f.key == key) return &f;
    }
    return nullptr;
}

static size_t MeshSlotCount(const ComponentDecl& comp) {
    const std::string meshPath = comp.Get("Mesh");
    if (meshPath.empty()) return 0;
    const MeshSourceInfo* source = AssetCache::Get().GetMeshSource(meshPath);
    return source ? source->materialSlots.size() : 0;
}

static void BuildClassComponentsRows(ActorInstance& inst, std::vector<PropertyRow>& rows,
                                      const std::function<ActorInstance*()>& currentInstance,
                                      const std::function<void()>& onEdited,
                                      const std::function<void(const std::string&, const std::string&)>& onOpenAsset) {
    const ActorAssetData* classData = ActorClassCache::Get().GetOrLoad(inst.classAssetPath);

    PropertyRow classRow;
    classRow.kind = PropertyRowKind::ReadOnlyText;
    classRow.label = "Class";
    classRow.stringValue = AssetDisplayName(inst.classAssetPath);
    rows.push_back(classRow);

    PropertyRow editBtn;
    editBtn.kind = PropertyRowKind::Button;
    editBtn.label = "Edit Class";
    std::string graphPath = inst.classAssetPath;
    editBtn.onButtonPressed = [onOpenAsset, graphPath]() {
        if (onOpenAsset) onOpenAsset(graphPath, fs::path(graphPath).extension().string());
    };
    rows.push_back(editBtn);

    if (!classData) {
        PropertyRow msg;
        msg.kind = PropertyRowKind::ReadOnlyText;
        msg.label = "";
        msg.stringValue = "Could not load class asset.";
        rows.push_back(msg);
        return;
    }

    const auto& comps = classData->components;
    if (comps.empty()) {
        PropertyRow msg;
        msg.kind = PropertyRowKind::ReadOnlyText;
        msg.label = "";
        msg.stringValue = "No components on this class.";
        rows.push_back(msg);
        return;
    }

    const std::string classPath = inst.classAssetPath;
    for (size_t idx = 0; idx < comps.size(); idx++) {
        const ComponentDecl& base = comps[idx];

        PropertyRow header;
        header.id = "c" + std::to_string(idx) + ".header";
        header.kind = PropertyRowKind::Header;
        header.label = base.name + " (" + base.componentType + ")";
        rows.push_back(header);

        if (!ComponentRegistry::Get().Find(base.componentType)) continue;

        const std::string baseName = base.name;
        ComponentRowContext ctx;
        ctx.idPrefix = "c" + std::to_string(idx) + ".";
        ctx.cacheKey = "level:" + inst.name + ":" + ctx.idPrefix;
        ctx.onEdited = onEdited;

        auto currentBase = [classPath, idx]() -> const ComponentDecl* {
            const ActorAssetData* data = ActorClassCache::Get().GetOrLoad(classPath);
            return (data && idx < data->components.size()) ? &data->components[idx] : nullptr;
        };

        ctx.writeField = [currentInstance, currentBase, cacheKey = ctx.cacheKey](const std::string& key, const std::string& value) {
            ActorInstance* i = currentInstance();
            const ComponentDecl* b = currentBase();
            if (!i || !b) return;
            ComponentDecl resolved = ActorOverrides::Resolve(*b, *i);
            ComponentEditing::WriteField(LevelComponentCache(), cacheKey, resolved, key, value);
            std::string newValue = resolved.Get(key);
            std::string baseValue = b->Get(key);
            if (const ComponentFieldDesc* f = FindFieldDesc(b->componentType, key)) {
                ComponentDecl baseCopy = *b;
                baseValue = ComponentEditing::ReadField(LevelComponentCache(), cacheKey + "base:", baseCopy, *f);
                newValue = resolved.Get(key, f->defaultValue);
            }
            ActorOverrides::SetField(*i, b->name, key, newValue, baseValue);
        };
        ctx.readCurrent = [currentInstance, currentBase](const std::string& key, const std::string& defaultValue) {
            ActorInstance* i = currentInstance();
            const ComponentDecl* b = currentBase();
            if (!i || !b) return defaultValue;
            return ActorOverrides::Resolve(*b, *i).Get(key, defaultValue);
        };
        ctx.isFieldOverridden = [currentInstance, baseName](const std::string& key) {
            ActorInstance* i = currentInstance();
            return i && ActorOverrides::HasField(*i, baseName, key);
        };
        ctx.resetField = [currentInstance, baseName](const std::string& key) {
            if (ActorInstance* i = currentInstance()) ActorOverrides::ClearField(*i, baseName, key);
        };
        ctx.isArrayOverridden = [currentInstance, baseName](const std::string& key) {
            ActorInstance* i = currentInstance();
            return i && ActorOverrides::HasArray(*i, baseName, key);
        };
        ctx.resetArray = [currentInstance, baseName](const std::string& key) {
            if (ActorInstance* i = currentInstance()) ActorOverrides::ClearArray(*i, baseName, key);
        };

        ComponentDecl resolved = ActorOverrides::Resolve(base, inst);
        AddComponentFieldRows(resolved, ctx, rows);
    }
}

bool ApplyDetailsAssetPick(ActorInstance& inst, const std::string& rowId, const std::string& pickedPath) {
    if (inst.classAssetPath.empty()) {
        if (rowId.rfind("material:", 0) == 0) {
            int slot = atoi(rowId.c_str() + 9);
            std::vector<std::string>& materials = inst.component.arrayFields["Material"];
            if (slot < 0 || slot >= (int)materials.size()) return false;
            materials[slot] = pickedPath;
            return true;
        }
        if (rowId.rfind("asset:", 0) == 0) {
            inst.component.fields[rowId.substr(6)] = pickedPath;
            return true;
        }
        return false;
    }

    if (rowId.size() < 2 || rowId[0] != 'c') return false;
    size_t dot = rowId.find('.');
    if (dot == std::string::npos) return false;
    int idx = atoi(rowId.c_str() + 1);
    const ActorAssetData* classData = ActorClassCache::Get().GetOrLoad(inst.classAssetPath);
    if (!classData || idx < 0 || idx >= (int)classData->components.size()) return false;

    const ComponentDecl& base = classData->components[idx];
    const std::string rest = rowId.substr(dot + 1);
    if (rest.rfind("asset:", 0) == 0) {
        const std::string key = rest.substr(6);
        const ComponentFieldDesc* f = FindFieldDesc(base.componentType, key);
        ActorOverrides::SetField(inst, base.name, key, pickedPath, base.Get(key, f ? f->defaultValue : std::string()));
        return true;
    }
    if (rest.rfind("material:", 0) == 0) {
        int slot = atoi(rest.c_str() + 9);
        ComponentDecl resolved = ActorOverrides::Resolve(base, inst);
        std::vector<std::string> materials = resolved.arrayFields["Material"];
        materials.resize(MeshSlotCount(resolved));
        if (slot < 0 || slot >= (int)materials.size()) return false;
        materials[slot] = pickedPath;
        std::vector<std::string> baseMaterials = base.arrayFields.count("Material") ? base.arrayFields.at("Material") : std::vector<std::string>();
        baseMaterials.resize(materials.size());
        ActorOverrides::SetArray(inst, base.name, "Material", materials, baseMaterials);
        return true;
    }
    return false;
}

std::vector<PropertyRow> BuildActorPropertyRows(
    ActorInstance& inst,
    const std::function<ActorInstance*()>& currentInstance,
    const std::function<void()>& onEdited,
    const std::function<void(const std::string&, const std::string&)>& onOpenAsset) {

    std::vector<PropertyRow> rows;

    PropertyRow classHeader;
    classHeader.kind = PropertyRowKind::Header;
    classHeader.label = inst.className;
    rows.push_back(classHeader);

    PropertyRow nameRow;
    nameRow.id = "name";
    nameRow.kind = PropertyRowKind::String;
    nameRow.label = "Name";
    nameRow.stringValue = inst.name;
    nameRow.setString = [currentInstance, onEdited](const std::string& v) {
        ActorInstance* i = currentInstance();
        if (!i) return;
        i->name = v;
        if (onEdited) onEdited();
    };
    rows.push_back(nameRow);

    auto vec3Row = [&](const char* id, const char* label, float x, float y, float z,
                        std::function<void(float, float, float)> setter) {
        PropertyRow row;
        row.id = id;
        row.kind = PropertyRowKind::Vec3;
        row.label = label;
        row.vec3[0] = x; row.vec3[1] = y; row.vec3[2] = z;
        row.setVec3 = setter;
        rows.push_back(row);
    };

    vec3Row("position", "Position", inst.posX, inst.posY, inst.posZ, [currentInstance, onEdited](float x, float y, float z) {
        ActorInstance* i = currentInstance();
        if (!i) return;
        i->posX = x; i->posY = y; i->posZ = z;
        if (onEdited) onEdited();
    });
    vec3Row("rotation", "Rotation", inst.rotX, inst.rotY, inst.rotZ, [currentInstance, onEdited](float x, float y, float z) {
        ActorInstance* i = currentInstance();
        if (!i) return;
        i->rotX = x; i->rotY = y; i->rotZ = z;
        if (onEdited) onEdited();
    });
    vec3Row("scale", "Scale", inst.scaleX, inst.scaleY, inst.scaleZ, [currentInstance, onEdited](float x, float y, float z) {
        ActorInstance* i = currentInstance();
        if (!i) return;
        i->scaleX = x; i->scaleY = y; i->scaleZ = z;
        if (onEdited) onEdited();
    });

    if (!inst.classAssetPath.empty()) {
        BuildClassComponentsRows(inst, rows, currentInstance, onEdited, onOpenAsset);
    } else if (inst.hasComponent) {
        BuildInlineComponentRows(inst, rows, currentInstance, onEdited);
    }

    return rows;
}
