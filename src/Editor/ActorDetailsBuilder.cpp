#include "Editor/EffectListRows.h"
#include <algorithm>
#include "ActorDetailsBuilder.h"
#include "Core/CollisionLayers.h"
#include "Runtime/AssetCache.h"
#include "Editor/ComponentEditing.h"
#include "Core/StarAsset.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/ActorOverrides.h"
#include "Runtime/ComponentIds.h"
#include "Core/ExposedValueText.h"
#include "Runtime/ComponentTree.h"
#include "Editor/PropertyRowBuilders.h"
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

struct ComponentListEntry {
    std::string id;
    std::string name;
    std::string type;
    int depth = 0;
    bool overridden = false;
};

static void AddComponentListRows(std::vector<PropertyRow>& rows, const std::vector<ComponentListEntry>& entries,
                                 const std::string& selectedId, const std::function<void(const std::string&)>& onSelect) {
    if (entries.size() <= 1) return;

    PropertyRow header;
    header.kind = PropertyRowKind::Header;
    header.label = "Components";
    rows.push_back(header);

    for (const ComponentListEntry& entry : entries) {
        const std::string id = entry.id;
        Color color = id == selectedId ? Color{ 60, 100, 160, 255 } : Color{ 0, 0, 0, 0 };
        rows.push_back(PropertyRows::CellsRow("clist." + id, {
            PropertyRows::ButtonCell(entry.name + (entry.overridden ? " *" : ""), 0.0f,
                                     [onSelect, id](Rectangle) { if (onSelect) onSelect(id); }, color),
            PropertyRows::LabelCell(entry.type, 110.0f)
        }, (float)entry.depth * 12.0f));
    }
}

static PropertyRow MakeVariableValueRow(const std::string& id, const std::string& label, ExposedType type,
                                         const std::string& value, std::function<void(const std::string&)> setText) {
    switch (type) {
        case ExposedType::Bool:
            return PropertyRows::BoolRow(id, label, ExposedValueText::ParseBool(value),
                [setText](bool enabled) { setText(ExposedValueText::FormatBool(enabled)); });
        case ExposedType::Int:
            return PropertyRows::FloatRow(id, label, ExposedValueText::ParseFloat(value), true,
                [setText](float v) { setText(ExposedValueText::FormatInt(v)); });
        case ExposedType::Float:
            return PropertyRows::FloatRow(id, label, ExposedValueText::ParseFloat(value), false,
                [setText](float v) { setText(ExposedValueText::FormatFloat(v)); });
        case ExposedType::String:
            return PropertyRows::StringRow(id, label, value, [setText](const std::string& v) { setText(v); });
        case ExposedType::Vec3:
        case ExposedType::Rotator: {
            float x = 0, y = 0, z = 0;
            ExposedValueText::ParseVec3(value, x, y, z);
            return PropertyRows::Vec3Row(id, label, x, y, z,
                [setText](float vx, float vy, float vz) { setText(ExposedValueText::FormatVec3(vx, vy, vz)); });
        }
        case ExposedType::Object:
            break;
    }
    return PropertyRows::ReadOnlyRow(id, label, value);
}

static std::vector<std::string> EffectiveVariableArray(const ActorInstance& inst, const ExposedVariable& var) {
    const VariableOverride* ovr = ActorOverrides::FindVariable(inst, var.name);
    return (ovr && ovr->isArray) ? ovr->arrayValues : var.arrayDefaults;
}

static void AddExposedVariableRows(ActorInstance& inst, const ActorAssetData& classData, std::vector<PropertyRow>& rows,
                                   const std::function<ActorInstance*()>& currentInstance,
                                   const std::function<void()>& onEdited) {
    const std::vector<ExposedVariable> variables = ActorClassCache::Get().ExposedVariables(inst.classAssetPath);
    if (variables.empty()) return;

    rows.push_back(PropertyRows::HeaderRow("vars.header", "Variables"));

    for (const ExposedVariable& var : variables) {
        const std::string name = var.name;
        const VariableOverride* ovr = ActorOverrides::FindVariable(inst, name);
        auto overridden = [currentInstance, name]() {
            ActorInstance* i = currentInstance();
            return i && ActorOverrides::FindVariable(*i, name) != nullptr;
        };
        auto reset = [currentInstance, name]() {
            if (ActorInstance* i = currentInstance()) ActorOverrides::ClearVariable(*i, name);
        };

        if (!var.isArray) {
            const std::string current = (ovr && !ovr->isArray) ? ovr->value : var.defaultValue;
            PropertyRow row = MakeVariableValueRow("var." + name, name, var.type, current,
                [currentInstance, onEdited, name, defaultValue = var.defaultValue](const std::string& text) {
                    ActorInstance* i = currentInstance();
                    if (!i) return;
                    ActorOverrides::SetVariable(*i, name, text, defaultValue);
                    if (onEdited) onEdited();
                });
            DecorateOverrideRow(row, overridden, reset, onEdited);
            rows.push_back(row);
            continue;
        }

        const std::vector<std::string> values = EffectiveVariableArray(inst, var);
        PropertyRow header = PropertyRows::HeaderRow("var." + name + ".h", name + " (" + std::to_string(values.size()) + ")");
        DecorateOverrideRow(header, overridden, reset, onEdited);
        rows.push_back(header);

        for (size_t i = 0; i < values.size(); i++) {
            rows.push_back(MakeVariableValueRow("var." + name + "." + std::to_string(i), "[" + std::to_string(i) + "]", var.type, values[i],
                [currentInstance, onEdited, var, i](const std::string& text) {
                    ActorInstance* inst = currentInstance();
                    if (!inst) return;
                    std::vector<std::string> next = EffectiveVariableArray(*inst, var);
                    if (i >= next.size()) return;
                    next[i] = text;
                    ActorOverrides::SetVariableArray(*inst, var.name, next, var.arrayDefaults);
                    if (onEdited) onEdited();
                }));
        }

        rows.push_back(PropertyRows::CellsRow("var." + name + ".buttons", {
            PropertyRows::ButtonCell("Add", 0.0f, [currentInstance, onEdited, var](Rectangle) {
                ActorInstance* inst = currentInstance();
                if (!inst) return;
                std::vector<std::string> next = EffectiveVariableArray(*inst, var);
                next.push_back(ExposedValueText::DefaultFor(var.type));
                ActorOverrides::SetVariableArray(*inst, var.name, next, var.arrayDefaults);
                if (onEdited) onEdited();
            }),
            PropertyRows::ButtonCell("Remove Last", 0.0f, [currentInstance, onEdited, var](Rectangle) {
                ActorInstance* inst = currentInstance();
                if (!inst) return;
                std::vector<std::string> next = EffectiveVariableArray(*inst, var);
                if (next.empty()) return;
                next.pop_back();
                ActorOverrides::SetVariableArray(*inst, var.name, next, var.arrayDefaults);
                if (onEdited) onEdited();
            })
        }));
    }
}

void BuildComponentOverrideRows(ActorInstance& inst, const std::vector<ComponentDecl>& comps, const std::string& activeId,
                                std::vector<PropertyRow>& rows, const std::function<ActorInstance*()>& currentInstance,
                                const std::function<void()>& onEdited) {
    const ComponentDecl* base = ComponentIds::FindById(comps, activeId);
    if (!base) return;

    const std::string classPath = inst.classAssetPath;
    auto currentBase = [classPath, activeId]() -> const ComponentDecl* {
        const ActorAssetData* data = ActorClassCache::Get().GetOrLoad(classPath);
        return data ? ComponentIds::FindById(ActorClassCache::Get().Merged(classPath).components, activeId) : nullptr;
    };

    PropertyRow header;
    header.id = "c:" + activeId + ".header";
    header.kind = PropertyRowKind::Header;
    header.label = base->name + " (" + base->componentType + ")";
    rows.push_back(header);

    if (ActorOverrides::HasAny(inst, *base)) {
        PropertyRow resetAll;
        resetAll.id = "c:" + activeId + ".resetall";
        resetAll.kind = PropertyRowKind::Button;
        resetAll.label = "Reset Component Overrides";
        resetAll.onButtonPressed = [currentInstance, currentBase, onEdited]() {
            ActorInstance* i = currentInstance();
            const ComponentDecl* b = currentBase();
            if (!i || !b) return;
            ActorOverrides::ClearComponent(*i, *b);
            if (onEdited) onEdited();
        };
        rows.push_back(resetAll);
    }

    ComponentDecl resolved = ActorOverrides::Resolve(*base, inst);

    const std::string idPrefix = "c:" + activeId + ".";
    auto addTransformRow = [&](const char* suffix, const char* label, const char* key, float x, float y, float z) {
        PropertyRow row;
        row.id = idPrefix + "xf." + suffix;
        row.kind = PropertyRowKind::Vec3;
        row.label = label;
        row.vec3[0] = x; row.vec3[1] = y; row.vec3[2] = z;
        const std::string transformKey = key;
        row.setVec3 = [currentInstance, currentBase, transformKey, onEdited](float vx, float vy, float vz) {
            ActorInstance* i = currentInstance();
            const ComponentDecl* b = currentBase();
            if (!i || !b) return;
            ActorOverrides::SetTransform(*i, *b, transformKey, vx, vy, vz);
            if (onEdited) onEdited();
        };
        DecorateOverrideRow(row,
            [currentInstance, currentBase, transformKey]() {
                ActorInstance* i = currentInstance();
                const ComponentDecl* b = currentBase();
                return i && b && ActorOverrides::HasTransform(*i, *b, transformKey);
            },
            [currentInstance, currentBase, transformKey]() {
                ActorInstance* i = currentInstance();
                const ComponentDecl* b = currentBase();
                if (i && b) ActorOverrides::ClearTransform(*i, *b, transformKey);
            },
            onEdited);
        rows.push_back(row);
    };
    addTransformRow("pos", "Position", ActorOverrides::kPositionKey, resolved.posX, resolved.posY, resolved.posZ);
    addTransformRow("rot", "Rotation", ActorOverrides::kRotationKey, resolved.rotX, resolved.rotY, resolved.rotZ);
    addTransformRow("scl", "Scale", ActorOverrides::kScaleKey, resolved.scaleX, resolved.scaleY, resolved.scaleZ);

    if (!ComponentRegistry::Get().Find(base->componentType)) return;

    ComponentRowContext ctx;
    ctx.idPrefix = idPrefix;
    ctx.cacheKey = "level:" + inst.name + ":" + idPrefix;
    ctx.onEdited = onEdited;

    ctx.writeField = [currentInstance, currentBase, cacheKey = ctx.cacheKey](const std::string& key, const std::string& value) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        if (!i || !b) return;
        ComponentDecl resolvedCopy = ActorOverrides::Resolve(*b, *i);
        ComponentEditing::WriteField(LevelComponentCache(), cacheKey, resolvedCopy, key, value);
        std::string newValue = resolvedCopy.Get(key);
        std::string baseValue = b->Get(key);
        if (const ComponentFieldDesc* f = FindFieldDesc(b->componentType, key)) {
            ComponentDecl baseCopy = *b;
            baseValue = ComponentEditing::ReadField(LevelComponentCache(), cacheKey + "base:", baseCopy, *f);
            newValue = resolvedCopy.Get(key, f->defaultValue);
        }
        ActorOverrides::SetField(*i, *b, key, newValue, baseValue);
    };
    ctx.readCurrent = [currentInstance, currentBase](const std::string& key, const std::string& defaultValue) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        if (!i || !b) return defaultValue;
        return ActorOverrides::Resolve(*b, *i).Get(key, defaultValue);
    };
    ctx.isFieldOverridden = [currentInstance, currentBase](const std::string& key) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        return i && b && ActorOverrides::HasField(*i, *b, key);
    };
    ctx.resetField = [currentInstance, currentBase](const std::string& key) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        if (i && b) ActorOverrides::ClearField(*i, *b, key);
    };
    ctx.isArrayOverridden = [currentInstance, currentBase](const std::string& key) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        return i && b && ActorOverrides::HasArray(*i, *b, key);
    };
    ctx.resetArray = [currentInstance, currentBase](const std::string& key) {
        ActorInstance* i = currentInstance();
        const ComponentDecl* b = currentBase();
        if (i && b) ActorOverrides::ClearArray(*i, *b, key);
    };

    AddComponentFieldRows(resolved, ctx, rows);
}

static void BuildClassComponentsRows(ActorInstance& inst, std::vector<PropertyRow>& rows,
                                      const std::function<ActorInstance*()>& currentInstance,
                                      const std::function<void()>& onEdited,
                                      const std::function<void(const std::string&, const std::string&)>& onOpenAsset,
                                      const std::string& selectedComponentId,
                                      const std::function<void(const std::string&)>& onSelectComponent) {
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

    AddExposedVariableRows(inst, *classData, rows, currentInstance, onEdited);

    const std::vector<ComponentDecl> comps = ActorClassCache::Get().Merged(inst.classAssetPath).components;
    if (comps.empty()) {
        PropertyRow msg;
        msg.kind = PropertyRowKind::ReadOnlyText;
        msg.label = "";
        msg.stringValue = "No components on this class.";
        rows.push_back(msg);
        return;
    }

    std::vector<ComponentListEntry> entries;
    for (const ComponentTree::Entry& flat : ComponentTree::Flatten(comps)) {
        const ComponentDecl& comp = comps[flat.index];
        entries.push_back({ comp.id, comp.name, comp.componentType, flat.depth, ActorOverrides::HasAny(inst, comp) });
    }

    std::string activeId = entries.front().id;
    for (const ComponentListEntry& entry : entries) {
        if (entry.id == selectedComponentId) activeId = entry.id;
    }
    AddComponentListRows(rows, entries, activeId, onSelectComponent);

    BuildComponentOverrideRows(inst, comps, activeId, rows, currentInstance, onEdited);
}

static void BuildInlineComponentsRows(ActorInstance& inst, std::vector<PropertyRow>& rows,
                                       const std::function<ActorInstance*()>& currentInstance,
                                       const std::function<void()>& onEdited,
                                       const std::string& selectedComponentId,
                                       const std::function<void(const std::string&)>& onSelectComponent,
                                       const std::function<void()>& onAddComponent,
                                       const std::function<void(const std::string&)>& onRemoveComponent,
                                       const std::function<void()>& onPromoteToClass) {
    std::vector<ComponentListEntry> entries;
    for (const ComponentTree::Entry& flat : ComponentTree::Flatten(inst.components)) {
        const ComponentDecl& comp = inst.components[flat.index];
        entries.push_back({ comp.id, comp.name, comp.componentType, flat.depth, false });
    }

    std::string activeId = entries.empty() ? std::string() : entries.front().id;
    for (const ComponentListEntry& entry : entries) {
        if (entry.id == selectedComponentId) activeId = entry.id;
    }

    if (entries.empty()) {
        PropertyRow header;
        header.kind = PropertyRowKind::Header;
        header.label = "Components";
        rows.push_back(header);
    } else {
        AddComponentListRows(rows, entries, activeId, onSelectComponent);
    }

    PropertyRow addRow;
    addRow.id = "inline.add";
    addRow.kind = PropertyRowKind::Button;
    addRow.label = "Add Component";
    addRow.onButtonPressed = [onAddComponent]() { if (onAddComponent) onAddComponent(); };
    rows.push_back(addRow);

    if (onPromoteToClass) {
        PropertyRow promoteRow;
        promoteRow.id = "inline.promote";
        promoteRow.kind = PropertyRowKind::Button;
        promoteRow.label = "Promote To Class";
        promoteRow.onButtonPressed = [onPromoteToClass]() { onPromoteToClass(); };
        rows.push_back(promoteRow);
    }

    ComponentDecl* comp = ComponentIds::FindById(inst.components, activeId);
    if (!comp) return;

    PropertyRow removeRow;
    removeRow.id = "inline.remove";
    removeRow.kind = PropertyRowKind::Button;
    removeRow.label = "Remove Component";
    removeRow.onButtonPressed = [onRemoveComponent, activeId]() { if (onRemoveComponent) onRemoveComponent(activeId); };
    rows.push_back(removeRow);

    const std::string idPrefix = "c:" + activeId + ".";

    PropertyRow header;
    header.id = idPrefix + "header";
    header.kind = PropertyRowKind::Header;
    header.label = comp->name + " (" + comp->componentType + ")";
    rows.push_back(header);

    auto currentComp = [currentInstance, activeId]() -> ComponentDecl* {
        ActorInstance* i = currentInstance();
        return i ? ComponentIds::FindById(i->components, activeId) : nullptr;
    };

    PropertyRow nameRow;
    nameRow.id = idPrefix + "name";
    nameRow.kind = PropertyRowKind::String;
    nameRow.label = "Name";
    nameRow.stringValue = comp->name;
    nameRow.setString = [currentComp, onEdited](const std::string& v) {
        if (ComponentDecl* c = currentComp()) c->name = v;
        if (onEdited) onEdited();
    };
    rows.push_back(nameRow);

    PropertyRow parentRow;
    parentRow.id = idPrefix + "parent";
    parentRow.kind = PropertyRowKind::Button;
    std::string parentLabel = "None (Root)";
    if (const ComponentDecl* parentComp = ComponentIds::FindById(inst.components, comp->parentId)) parentLabel = parentComp->name;
    parentRow.label = "Parent: " + parentLabel;
    parentRow.onButtonPressed = [currentInstance, currentComp, onEdited]() {
        ActorInstance* i = currentInstance();
        ComponentDecl* c = currentComp();
        if (!i || !c) return;
        std::vector<std::string> options = ComponentTree::ValidParentIds(i->components, c->id);
        auto it = std::find(options.begin(), options.end(), c->parentId);
        size_t next = (it == options.end()) ? 0 : (size_t)(it - options.begin() + 1) % options.size();
        c->parentId = options[next];
        if (onEdited) onEdited();
    };
    rows.push_back(parentRow);

    auto addTransformRow = [&](const char* suffix, const char* label, float x, float y, float z, int which) {
        PropertyRow row;
        row.id = idPrefix + "xf." + suffix;
        row.kind = PropertyRowKind::Vec3;
        row.label = label;
        row.vec3[0] = x; row.vec3[1] = y; row.vec3[2] = z;
        row.setVec3 = [currentComp, onEdited, which](float vx, float vy, float vz) {
            ComponentDecl* c = currentComp();
            if (!c) return;
            if (which == 0) { c->posX = vx; c->posY = vy; c->posZ = vz; }
            else if (which == 1) { c->rotX = vx; c->rotY = vy; c->rotZ = vz; }
            else { c->scaleX = vx; c->scaleY = vy; c->scaleZ = vz; }
            if (onEdited) onEdited();
        };
        rows.push_back(row);
    };
    addTransformRow("pos", "Position", comp->posX, comp->posY, comp->posZ, 0);
    addTransformRow("rot", "Rotation", comp->rotX, comp->rotY, comp->rotZ, 1);
    addTransformRow("scl", "Scale", comp->scaleX, comp->scaleY, comp->scaleZ, 2);

    if (!ComponentRegistry::Get().Find(comp->componentType)) return;

    ComponentRowContext ctx;
    ctx.idPrefix = idPrefix;
    ctx.cacheKey = "level:" + inst.name + ":" + idPrefix;
    ctx.onEdited = onEdited;
    ctx.writeField = [currentComp, cacheKey = ctx.cacheKey](const std::string& key, const std::string& value) {
        if (ComponentDecl* c = currentComp()) ComponentEditing::WriteField(LevelComponentCache(), cacheKey, *c, key, value);
    };
    ctx.readCurrent = [currentComp](const std::string& key, const std::string& defaultValue) {
        ComponentDecl* c = currentComp();
        return c ? c->Get(key, defaultValue) : defaultValue;
    };

    AddComponentFieldRows(*comp, ctx, rows);
}

bool ApplyDetailsAssetPick(ActorInstance& inst, const std::string& rowId, const std::string& pickedPath) {
    if (inst.classAssetPath.empty()) {
        if (rowId.rfind("c:", 0) != 0) return false;
        size_t inlineDot = rowId.find('.');
        if (inlineDot == std::string::npos) return false;
        ComponentDecl* inlineComp = ComponentIds::FindById(inst.components, rowId.substr(2, inlineDot - 2));
        if (!inlineComp) return false;
        const std::string inlineRest = rowId.substr(inlineDot + 1);
        if (inlineRest.rfind("material:", 0) == 0) {
            int slot = atoi(inlineRest.c_str() + 9);
            std::vector<std::string>& materials = inlineComp->arrayFields["Material"];
            if (slot < 0 || slot >= (int)materials.size()) return false;
            materials[slot] = pickedPath;
            return true;
        }
        if (inlineRest.rfind("asset:", 0) == 0) {
            inlineComp->fields[inlineRest.substr(6)] = pickedPath;
            return true;
        }
        return false;
    }

    if (rowId.rfind("c:", 0) != 0) return false;
    size_t dot = rowId.find('.');
    if (dot == std::string::npos) return false;
    const std::string componentId = rowId.substr(2, dot - 2);
    const ActorAssetData* classData = ActorClassCache::Get().GetOrLoad(inst.classAssetPath);
    if (!classData) return false;
    const ComponentDecl* basePtr = ComponentIds::FindById(ActorClassCache::Get().Merged(inst.classAssetPath).components, componentId);
    if (!basePtr) return false;

    const ComponentDecl& base = *basePtr;
    const std::string rest = rowId.substr(dot + 1);
    if (rest.rfind("asset:", 0) == 0) {
        const std::string key = rest.substr(6);
        const ComponentFieldDesc* f = FindFieldDesc(base.componentType, key);
        ActorOverrides::SetField(inst, base, key, pickedPath, base.Get(key, f ? f->defaultValue : std::string()));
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
        ActorOverrides::SetArray(inst, base, "Material", materials, baseMaterials);
        return true;
    }
    return false;
}

std::vector<PropertyRow> BuildActorPropertyRows(
    ActorInstance& inst,
    const std::function<ActorInstance*()>& currentInstance,
    const std::function<void()>& onEdited,
    const std::function<void(const std::string&, const std::string&)>& onOpenAsset,
    const std::string& selectedComponentId,
    const std::function<void(const std::string&)>& onSelectComponent,
    const std::function<void()>& onAddComponent,
    const std::function<void(const std::string&)>& onRemoveComponent,
    const std::function<void()>& onPromoteToClass) {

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

    ActorSettings classSettings;
    if (!inst.classAssetPath.empty() && !ActorClassCache::Get().ResolveChain(inst.classAssetPath).levels.empty()) {
        classSettings = ActorClassCache::Get().Merged(inst.classAssetPath).settings;
    }
    auto netRow = [&](const char* id, const char* label, int ActorInstance::*field, bool classValue) {
        const int chosen = inst.*field;
        rows.push_back(PropertyRows::BoolRow(id, label, chosen < 0 ? classValue : chosen == 1,
            [currentInstance, onEdited, field, classValue](bool value) {
                ActorInstance* i = currentInstance();
                if (!i) return;
                i->*field = value == classValue ? -1 : (value ? 1 : 0);
                if (onEdited) onEdited();
            }));
    };
    netRow("replicates", "Actor Replicates", &ActorInstance::replicates, classSettings.replicates);
    netRow("replicateMovement", "Replicate Movement", &ActorInstance::replicateMovement, classSettings.replicateMovement);
    netRow("extrapolateMovement", "Extrapolate Movement", &ActorInstance::extrapolateMovement, classSettings.extrapolateMovement);

    if (!inst.classAssetPath.empty()) {
        BuildClassComponentsRows(inst, rows, currentInstance, onEdited, onOpenAsset, selectedComponentId, onSelectComponent);
    } else {
        BuildInlineComponentsRows(inst, rows, currentInstance, onEdited, selectedComponentId, onSelectComponent,
                                  onAddComponent, onRemoveComponent, onPromoteToClass);
    }

    return rows;
}
