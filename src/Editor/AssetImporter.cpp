#include "AssetImporter.h"
#include "Core/ConversionTemp.h"
#include "Core/Project.h"
#include "Core/StarEngineHome.h"
#include "Core/PathSafety.h"
#include "Core/StarAsset.h"
#include "Core/StarMaterial.h"
#include "Core/SourceVendoring.h"
#include "Core/ObjMtlParser.h"
#include "ImportDetailsPanel.h"
#include "Runtime/AssetCache.h"
#include "raylib.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>
#include <utility>
#include <cstdio>

namespace fs = std::filesystem;

namespace {

std::vector<uint8_t> ReadFileBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string SanitizeFileNamePart(const std::string& name) {
    std::string result = name;
    for (char& c : result) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|') {
            c = '_';
        }
    }
    return result;
}

fs::path UniqueTargetPath(const fs::path& folder, const std::string& baseName, const std::string& ext) {
    fs::path target = folder / (baseName + ext);
    int suffix = 1;
    while (fs::exists(target)) target = folder / (baseName + "_" + std::to_string(suffix++) + ext);
    return target;
}

std::string SanitizeFileNameComponent(const std::string& name) {
    std::string result = name;
    for (char& c : result) {
        unsigned char uc = (unsigned char)c;
        if (c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' ||
            c == '|' || c == '?' || c == '*' || uc < 0x20) {
            c = '_';
        }
    }
    while (!result.empty() && (result.back() == '.' || result.back() == ' ')) result.pop_back();
    if (result.empty()) result = "Unnamed";
    return result;
}

std::string ExtractJsonNameField(const std::string& obj) {
    int depth = 0;
    size_t i = 0;
    while (i < obj.size()) {
        char c = obj[i];
        if (c == '"') {
            size_t strStart = i + 1;
            size_t strEnd = strStart;
            while (strEnd < obj.size() && obj[strEnd] != '"') {
                if (obj[strEnd] == '\\') strEnd++;
                strEnd++;
            }
            std::string key = obj.substr(strStart, std::min(strEnd, obj.size()) - strStart);
            i = strEnd + 1;
            if (depth == 1 && key == "name") {
                while (i < obj.size() && (obj[i] == ' ' || obj[i] == ':' || obj[i] == '\t' ||
                                           obj[i] == '\n' || obj[i] == '\r')) i++;
                if (i < obj.size() && obj[i] == '"') {
                    size_t vStart = i + 1;
                    size_t vEnd = vStart;
                    std::string value;
                    while (vEnd < obj.size() && obj[vEnd] != '"') {
                        if (obj[vEnd] == '\\' && vEnd + 1 < obj.size()) {
                            value += obj[vEnd + 1];
                            vEnd += 2;
                            continue;
                        }
                        value += obj[vEnd];
                        vEnd++;
                    }
                    return value;
                }
            }
            continue;
        }
        if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') depth--;
        i++;
    }
    return "";
}

std::string ExtractGltfOrGlbJsonText(const std::vector<uint8_t>& bytes) {
    if (bytes.size() >= 20 && bytes[0] == 'g' && bytes[1] == 'l' && bytes[2] == 'T' && bytes[3] == 'F') {
        uint32_t chunkLength = 0, chunkType = 0;
        std::memcpy(&chunkLength, &bytes[12], 4);
        std::memcpy(&chunkType, &bytes[16], 4);
        if (chunkType != 0x4E4F534Au) return "";
        size_t jsonStart = 20;
        if (jsonStart + chunkLength > bytes.size()) return "";
        return std::string(reinterpret_cast<const char*>(&bytes[jsonStart]), chunkLength);
    }
    return std::string(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

std::vector<std::string> ExtractGltfMaterialNames(const fs::path& absoluteSrc) {
    std::vector<std::string> names;
    std::vector<uint8_t> bytes = ReadFileBytes(absoluteSrc);
    if (bytes.empty()) return names;

    std::string json = ExtractGltfOrGlbJsonText(bytes);
    if (json.empty()) return names;

    size_t matKeyPos = json.find("\"materials\"");
    if (matKeyPos == std::string::npos) return names;
    size_t arrStart = json.find('[', matKeyPos);
    if (arrStart == std::string::npos) return names;

    size_t i = arrStart + 1;
    int depth = 0;
    size_t objStart = std::string::npos;
    while (i < json.size()) {
        char c = json[i];
        if (c == '"') {
            size_t strEnd = i + 1;
            while (strEnd < json.size() && json[strEnd] != '"') {
                if (json[strEnd] == '\\') strEnd++;
                strEnd++;
            }
            i = strEnd + 1;
            continue;
        }
        if (c == '{') {
            if (depth == 0) objStart = i;
            depth++;
        } else if (c == '}') {
            depth--;
            if (depth == 0 && objStart != std::string::npos) {
                names.push_back(ExtractJsonNameField(json.substr(objStart, i - objStart + 1)));
                objStart = std::string::npos;
            }
        } else if (c == '[') {
            depth++;
        } else if (c == ']') {
            if (depth == 0) break;
            depth--;
        }
        i++;
    }
    return names;
}

std::vector<ImportMessage>& ImportMessages() {
    static std::vector<ImportMessage> messages;
    return messages;
}

std::vector<ImportMessage>& PendingConversionMessages() {
    static std::vector<ImportMessage> messages;
    return messages;
}

void BeginImportMessages() {
    ImportMessages() = std::move(PendingConversionMessages());
    PendingConversionMessages().clear();
}

void AddImportWarning(const std::string& text) {
    ImportMessages().push_back({ ImportMessageLevel::Warning, text });
}

void ExtractAnimations(const fs::path& absoluteSrc, const fs::path& folder, const fs::path& contentRoot,
                       const std::string& group, bool replaceVendored) {
    std::error_code ec;
    std::string absoluteSrcStr = fs::absolute(absoluteSrc, ec).string();

    std::string ext = absoluteSrc.extension().string();
    for (char& c : ext) c = (char)tolower(c);
    float sourceFps = (ext == ".gltf" || ext == ".glb") ? 60.0f : 30.0f;

    std::unordered_map<std::string, fs::path> existingByName;
    if (fs::exists(folder, ec)) {
        for (const auto& entry : fs::directory_iterator(folder, ec)) {
            if (entry.path().extension() != ".staranim") continue;
            StarAsset existing;
            if (!StarAsset::LoadFromFile(entry.path().string(), existing)) continue;
            if (existing.assetType != "Animation") continue;
            std::string existingSrc = existing.sourcePath;
            if (existingSrc.empty() || existingSrc != absoluteSrcStr) continue;
            existingByName[existing.animName] = entry.path();
        }
    }

    int animCount = 0;
    ModelAnimation* anims = LoadModelAnimations(absoluteSrc.string().c_str(), &animCount);
    if (anims == nullptr || animCount <= 0) return;

    const std::string vendoredSource = SourceVendoring::Vendor(contentRoot.string(), absoluteSrcStr, group, replaceVendored);
    if (vendoredSource.empty()) {
        TraceLog(LOG_WARNING, "IMPORT: Failed to vendor source for animations of \"%s\"", absoluteSrc.filename().string().c_str());
    }

    for (int i = 0; i < animCount; i++) {
        const ModelAnimation& anim = anims[i];
        std::string clipName = anim.name[0] != '\0' ? std::string(anim.name) : ("Anim_" + std::to_string(i));
        std::string safeClipName = SanitizeFileNameComponent(clipName);

        StarAsset animAsset;
        animAsset.assetType = "Animation";
        animAsset.sourcePath = absoluteSrcStr;
        animAsset.vendoredSourcePath = vendoredSource;
        animAsset.animSourceIndex = i;
        animAsset.animName = clipName;
        animAsset.animFrameCount = anim.keyframeCount;
        animAsset.animBoneCount = anim.boneCount;
        animAsset.animFramesPerSecond = sourceFps;

        fs::path target;
        auto foundExisting = existingByName.find(clipName);
        if (foundExisting != existingByName.end()) {
            target = foundExisting->second;
        } else {
            target = UniqueTargetPath(folder, absoluteSrc.stem().string() + "_" + safeClipName, ".staranim");
        }

        if (!animAsset.SaveToFile(target.string())) {
            TraceLog(LOG_WARNING, "IMPORT: Failed to write animation asset \"%s\" to %s",
                     clipName.c_str(), target.string().c_str());
        }
    }

    UnloadModelAnimations(anims, animCount);
}

StarAsset BuildMeshAsset(const fs::path& absoluteSrc, const std::filesystem::path& folder,
                         const std::filesystem::path& contentRoot,
                         const std::vector<MaterialSlot>& previousSlots,
                         const std::string& group, bool replaceVendored) {
    std::error_code ec;
    StarAsset asset;
    asset.assetType = "Mesh";
    asset.sourcePath = fs::absolute(absoluteSrc, ec).string();
    asset.vendoredSourcePath = SourceVendoring::Vendor(contentRoot.string(), asset.sourcePath, group, replaceVendored);

    std::string srcExtLower = absoluteSrc.extension().string();
    for (char& c : srcExtLower) c = (char)tolower(c);
    bool isGltfFormat = (srcExtLower == ".gltf" || srcExtLower == ".glb");
    float defaultScale = isGltfFormat ? 1.0f : 100.0f;
    asset.importScaleX = asset.importScaleY = asset.importScaleZ = defaultScale;

    auto findPreviousSlot = [&](const std::string& usemtlName) -> const MaterialSlot* {
        for (const MaterialSlot& old : previousSlots) {
            if (old.usemtlName == usemtlName) return &old;
        }
        return nullptr;
    };

    if (ObjMtlParser::IsObjFile(absoluteSrc)) {
        std::vector<uint8_t> objBytes = ReadFileBytes(absoluteSrc);
        for (const std::string& mtlName : ObjMtlParser::ParseMtllibReferences(objBytes)) {
            fs::path mtlPath = PathSafety::ResolveMtlReference(absoluteSrc.parent_path(), mtlName);
            if (mtlPath.empty()) continue;

            std::vector<uint8_t> mtlBytes = ReadFileBytes(mtlPath);
            for (const ObjMtlParser::MtlMaterial& mat : ObjMtlParser::ParseMtlMaterials(mtlBytes)) {
                MaterialSlot slot;
                slot.usemtlName = mat.name;

                const MaterialSlot* existing = findPreviousSlot(mat.name);
                if (existing && !existing->materialPath.empty() &&
                    fs::exists(contentRoot / existing->materialPath, ec)) {
                    slot.materialPath = existing->materialPath;
                    asset.materialSlots.push_back(slot);
                    continue;
                }

                StarMaterial starMat;
                starMat.baseColor = Color{mat.colorR, mat.colorG, mat.colorB, mat.colorA};

                if (!mat.texturePath.empty()) {
                    fs::path texPath = PathSafety::ResolveTextureReference(mtlPath.parent_path(), mat.texturePath);
                    if (texPath.empty()) {
                        AddImportWarning("Texture not found: material \"" + mat.name + "\" uses \"" + mat.texturePath +
                                         "\", which is missing or outside the model's folder. Import the texture separately and assign it to the material.");
                    } else {
                        fs::path texTarget = UniqueTargetPath(folder, fs::path(mat.texturePath).stem().string(), ".startex");
                        StarAsset texAsset;
                        texAsset.assetType = "Texture";
                        texAsset.sourcePath = fs::absolute(texPath, ec).string();
                        texAsset.vendoredSourcePath =
                            SourceVendoring::Vendor(contentRoot.string(), texAsset.sourcePath, group, replaceVendored);
                        if (texAsset.SaveToFile(texTarget.string())) {
                            starMat.textureAssetPath = fs::relative(texTarget, contentRoot, ec).generic_string();
                        }
                    }
                }

                fs::path matTarget = UniqueTargetPath(folder, mat.name.empty() ? fs::path(absoluteSrc).stem().string() : mat.name, ".starmat");
                if (starMat.SaveToFile(matTarget.string())) {
                    slot.materialPath = fs::relative(matTarget, contentRoot, ec).generic_string();
                }

                asset.materialSlots.push_back(slot);
            }
        }
    } else {
        Model rawModel = LoadModel(absoluteSrc.string().c_str());
        std::vector<std::string> gltfMaterialNames = ExtractGltfMaterialNames(absoluteSrc);
        int startIdx = isGltfFormat ? 1 : 0;
        if (rawModel.materialCount > startIdx) {
            for (int i = startIdx; i < rawModel.materialCount; i++) {
                Material& srcMat = rawModel.materials[i];
                MaterialSlot slot;
                int nameIdx = i - startIdx;
                if ((size_t)nameIdx < gltfMaterialNames.size() && !gltfMaterialNames[nameIdx].empty()) {
                    slot.usemtlName = gltfMaterialNames[nameIdx];
                } else {
                    slot.usemtlName = "Material_" + std::to_string(nameIdx);
                }

                const MaterialSlot* existing = findPreviousSlot(slot.usemtlName);
                if (existing && !existing->materialPath.empty() &&
                    fs::exists(contentRoot / existing->materialPath, ec)) {
                    slot.materialPath = existing->materialPath;
                    asset.materialSlots.push_back(slot);
                    continue;
                }

                StarMaterial starMat;
                Color mapColor = srcMat.maps[MATERIAL_MAP_ALBEDO].color;
                starMat.baseColor = mapColor;

                std::string safeName = SanitizeFileNamePart(slot.usemtlName);

                Texture2D srcTex = srcMat.maps[MATERIAL_MAP_ALBEDO].texture;
                if (srcTex.id != 0 && srcTex.width > 1 && srcTex.height > 1) {
                    Image img = LoadImageFromTexture(srcTex);
                    if (img.data != nullptr) {
                        fs::path pngPath;
                        std::string pngRelative;
                        if (SourceVendoring::ReserveFile(contentRoot.string(), group,
                                                          SanitizeFileNameComponent(absoluteSrc.stem().string() + "_" + safeName) + ".png",
                                                          pngPath, pngRelative)
                            && ExportImage(img, pngPath.string().c_str())) {
                            fs::path texTarget = UniqueTargetPath(folder, pngPath.stem().string(), ".startex");
                            StarAsset texAsset;
                            texAsset.assetType = "Texture";
                            texAsset.sourcePath = fs::absolute(pngPath, ec).string();
                            texAsset.vendoredSourcePath = pngRelative;
                            if (texAsset.SaveToFile(texTarget.string())) {
                                starMat.textureAssetPath = fs::relative(texTarget, contentRoot, ec).generic_string();
                            }
                        }
                        UnloadImage(img);
                    }
                }

                fs::path matTarget = UniqueTargetPath(folder, absoluteSrc.stem().string() + "_" + safeName, ".starmat");
                if (starMat.SaveToFile(matTarget.string())) {
                    slot.materialPath = fs::relative(matTarget, contentRoot, ec).generic_string();
                }

                asset.materialSlots.push_back(slot);
            }
        }

        if (rawModel.skeleton.boneCount > 0 && rawModel.skeleton.bones != nullptr && rawModel.skeleton.bindPose != nullptr) {
            asset.hasSkeleton = true;
            asset.skeleton.reserve(rawModel.skeleton.boneCount);
            for (unsigned int i = 0; i < rawModel.skeleton.boneCount; i++) {
                SkeletonBone bone;
                bone.name = rawModel.skeleton.bones[i].name;
                bone.parentIndex = rawModel.skeleton.bones[i].parent;

                const Transform& t = rawModel.skeleton.bindPose[i];
                bone.bindPosX = t.translation.x;
                bone.bindPosY = t.translation.y;
                bone.bindPosZ = t.translation.z;
                bone.bindRotX = t.rotation.x;
                bone.bindRotY = t.rotation.y;
                bone.bindRotZ = t.rotation.z;
                bone.bindRotW = t.rotation.w;
                bone.bindScaleX = t.scale.x;
                bone.bindScaleY = t.scale.y;
                bone.bindScaleZ = t.scale.z;

                asset.skeleton.push_back(bone);
            }
        }

        UnloadModel(rawModel);
    }

    return asset;
}

}

namespace AssetImporter {

MeshImportPreview InspectMeshSource(const std::string& srcPath) {
    MeshImportPreview preview;
    fs::path src(srcPath);
    std::error_code ec;
    fs::path absoluteSrc = fs::absolute(src, ec);
    if (ec) absoluteSrc = src;
    if (!fs::exists(absoluteSrc, ec)) return preview;

    if (ObjMtlParser::IsObjFile(absoluteSrc)) {
        std::vector<uint8_t> objBytes = ReadFileBytes(absoluteSrc);
        for (const std::string& mtlName : ObjMtlParser::ParseMtllibReferences(objBytes)) {
            fs::path mtlPath = PathSafety::ResolveMtlReference(absoluteSrc.parent_path(), mtlName);
            if (mtlPath.empty()) continue;
            std::vector<uint8_t> mtlBytes = ReadFileBytes(mtlPath);
            for (const ObjMtlParser::MtlMaterial& mat : ObjMtlParser::ParseMtlMaterials(mtlBytes)) {
                preview.materialNames.push_back(mat.name);
            }
        }
        preview.materialCount = (int)preview.materialNames.size();
    } else {
        std::string ext = absoluteSrc.extension().string();
        for (char& c : ext) c = (char)tolower(c);
        bool isGltfFormat = (ext == ".gltf" || ext == ".glb");
        int startIdx = isGltfFormat ? 1 : 0;

        Model rawModel = LoadModel(absoluteSrc.string().c_str());
        preview.materialCount = (rawModel.materialCount > startIdx) ? (rawModel.materialCount - startIdx) : 0;
        std::vector<std::string> gltfNames = ExtractGltfMaterialNames(absoluteSrc);
        for (int i = startIdx; i < rawModel.materialCount; i++) {
            int nameIdx = i - startIdx;
            if ((size_t)nameIdx < gltfNames.size() && !gltfNames[nameIdx].empty()) preview.materialNames.push_back(gltfNames[nameIdx]);
            else preview.materialNames.push_back("Material_" + std::to_string(nameIdx));
        }
        preview.hasSkeleton = rawModel.skeleton.boneCount > 0;
        preview.skeletonBoneCount = rawModel.skeleton.boneCount;
        UnloadModel(rawModel);

        int animCount = 0;
        ModelAnimation* anims = LoadModelAnimations(absoluteSrc.string().c_str(), &animCount);
        if (anims != nullptr) {
            for (int i = 0; i < animCount; i++) {
                preview.animationNames.push_back(
                    anims[i].name[0] != '\0' ? std::string(anims[i].name) : ("Anim_" + std::to_string(i)));
            }
            UnloadModelAnimations(anims, animCount);
        }
    }

    preview.valid = true;
    return preview;
}

bool ConvertSourceFile(const SourceFormatConverter& converter, const std::string& srcPath,
                       std::string& outConvertedPath, std::string& outError) {
    PendingConversionMessages().clear();

    const fs::path root = fs::path(StarEngineHome::Directory()) / "ImportTemp";
    ConversionTemp::PurgeStale(root, std::chrono::hours(24));
    const std::string dir = ConversionTemp::CreateDirectory(root);
    if (dir.empty()) {
        outError = "Could not create a temporary folder for the conversion.";
        return false;
    }

    std::vector<std::string> warnings;
    std::string converted;
    std::error_code ec;
    if (!converter.Run(srcPath, dir, converted, outError, warnings)) {
        fs::remove_all(dir, ec);
        return false;
    }
    if (converted.empty() || !PathSafety::IsInside(dir, converted) || !fs::is_regular_file(converted, ec)) {
        fs::remove_all(dir, ec);
        outError = "The converter did not produce a file in its output folder.";
        return false;
    }

    for (const std::string& warning : warnings) {
        PendingConversionMessages().push_back({ ImportMessageLevel::Warning, warning });
    }
    outConvertedPath = converted;
    return true;
}

std::string NewVendorGroup(const std::string& baseName) {
    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    return SourceVendoring::NewGroupName(contentRoot.string(), baseName);
}

std::vector<ImportMessage> TakeImportMessages() {
    std::vector<ImportMessage> taken;
    taken.swap(ImportMessages());
    return taken;
}

std::string CookAnimationsOnly(const std::string& srcPath, const std::string& targetFolder) {
    BeginImportMessages();
    fs::path src(srcPath);
    std::error_code ec;
    fs::path absoluteSrc = fs::absolute(src, ec);
    if (ec) absoluteSrc = src;

    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    fs::path folder = targetFolder.empty() ? contentRoot : fs::path(targetFolder);

    ExtractAnimations(absoluteSrc, folder, contentRoot, SourceVendoring::NewGroupName(contentRoot.string(), absoluteSrc.stem().string()), false);
    return folder.string();
}

std::string Cook(const std::string& srcPath, const std::string& assetType, const std::string& extension,
                  const std::string& targetFolder, const std::string& vendorGroup) {
    BeginImportMessages();
    fs::path src(srcPath);
    std::error_code ec;
    fs::path absoluteSrc = fs::absolute(src, ec);
    if (ec) absoluteSrc = src;

    std::string assetName = absoluteSrc.stem().string();
    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    fs::path folder = targetFolder.empty() ? contentRoot : fs::path(targetFolder);
    fs::path target = UniqueTargetPath(folder, assetName, extension);

    const std::string group = !vendorGroup.empty() ? vendorGroup
                                                    : SourceVendoring::NewGroupName(contentRoot.string(), target.stem().string());

    StarAsset asset;
    if (assetType == "Mesh") {
        asset = BuildMeshAsset(absoluteSrc, folder, contentRoot, {}, group, false);
        ExtractAnimations(absoluteSrc, folder, contentRoot, group, false);
    } else {
        asset.assetType = assetType;
        asset.sourcePath = absoluteSrc.string();
        asset.vendoredSourcePath = SourceVendoring::Vendor(contentRoot.string(), asset.sourcePath, group);
    }

    if (asset.SaveToFile(target.string())) {
        return target.string();
    }
    return "";
}

StarAsset RebuildFromSource(const StarAsset& original, const fs::path& absoluteSrc, const fs::path& folder,
                             const fs::path& contentRoot, const std::string& starAssetPath, bool forceRevendor) {
    std::string group = SourceVendoring::GroupOf(original.vendoredSourcePath);
    if (group.empty()) group = SourceVendoring::NewGroupName(contentRoot.string(), fs::path(starAssetPath).stem().string());

    StarAsset rebuilt;
    if (original.assetType == "Mesh") {
        rebuilt = BuildMeshAsset(absoluteSrc, folder, contentRoot, original.materialSlots, group, true);
        ExtractAnimations(absoluteSrc, folder, contentRoot, group, true);
    } else if (original.assetType == "Animation") {
        int animCount = 0;
        ModelAnimation* anims = LoadModelAnimations(absoluteSrc.string().c_str(), &animCount);
        rebuilt.assetType = "Animation";
        rebuilt.sourcePath = absoluteSrc.string();
        rebuilt.vendoredSourcePath = forceRevendor
            ? SourceVendoring::Vendor(contentRoot.string(), rebuilt.sourcePath, group, true)
            : original.vendoredSourcePath;
        rebuilt.animName = original.animName;
        std::string srcExt = absoluteSrc.extension().string();
        for (char& c : srcExt) c = (char)tolower(c);
        rebuilt.animFramesPerSecond = (srcExt == ".gltf" || srcExt == ".glb") ? 60.0f : 30.0f;
        bool matched = false;
        if (anims != nullptr) {
            for (int i = 0; i < animCount; i++) {
                if (original.animName == anims[i].name) {
                    rebuilt.animSourceIndex = i;
                    rebuilt.animFrameCount = anims[i].keyframeCount;
                    rebuilt.animBoneCount = anims[i].boneCount;
                    matched = true;
                    break;
                }
            }
            UnloadModelAnimations(anims, animCount);
        }
        if (!matched) {
            rebuilt.animSourceIndex = original.animSourceIndex;
            rebuilt.animFrameCount = original.animFrameCount;
            rebuilt.animBoneCount = original.animBoneCount;
        }
    } else {
        rebuilt.assetType = original.assetType;
        rebuilt.sourcePath = absoluteSrc.string();
        rebuilt.vendoredSourcePath = SourceVendoring::Vendor(contentRoot.string(), rebuilt.sourcePath, group, true);
    }

    rebuilt.importPosX = original.importPosX;
    rebuilt.importPosY = original.importPosY;
    rebuilt.importPosZ = original.importPosZ;
    rebuilt.importRotX = original.importRotX;
    rebuilt.importRotY = original.importRotY;
    rebuilt.importRotZ = original.importRotZ;
    rebuilt.importScaleX = original.importScaleX;
    rebuilt.importScaleY = original.importScaleY;
    rebuilt.importScaleZ = original.importScaleZ;

    if (!rebuilt.materialSlots.empty() && !original.materialSlots.empty()) {
        for (size_t i = 0; i < rebuilt.materialSlots.size(); i++) {
            for (const MaterialSlot& old : original.materialSlots) {
                if (rebuilt.materialSlots[i].usemtlName == old.usemtlName) {
                    rebuilt.materialSlots[i].materialPath = old.materialPath;
                    break;
                }
            }
        }
    } else {
        rebuilt.materialSlots = original.materialSlots;
    }

    return rebuilt;
}

bool SaveAndRefresh(const StarAsset& rebuilt, const std::string& starAssetPath) {
    if (!rebuilt.SaveToFile(starAssetPath)) return false;
    if (rebuilt.assetType == "Mesh") {
        AssetCache::Get().ReloadModel(rebuilt.ResolveSourcePath());
    } else if (rebuilt.assetType == "Texture") {
        AssetCache::Get().ReloadTexture(starAssetPath);
    } else if (rebuilt.assetType == "Animation") {
        AssetCache::Get().ReloadAnimation(starAssetPath);
    }
    return true;
}

}

namespace AssetImporter {

bool NeedsReimportFromFile(const std::string& starAssetPath) {
    StarAsset asset;
    if (!StarAsset::LoadFromFile(starAssetPath, asset)) return false;
    if (asset.sourcePath.empty()) return false;

    std::error_code ec;
    if (fs::exists(asset.sourcePath, ec)) return false;

    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    if (!asset.vendoredSourcePath.empty() && fs::exists(contentRoot / asset.vendoredSourcePath, ec)) return false;

    return true;
}

std::string Reimport(const std::string& starAssetPath) {
    BeginImportMessages();
    StarAsset asset;
    if (!StarAsset::LoadFromFile(starAssetPath, asset)) return "";
    if (asset.sourcePath.empty()) return "";

    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    fs::path folder = fs::path(starAssetPath).parent_path();

    fs::path src(asset.sourcePath);
    std::error_code ec;
    if (!fs::exists(src, ec)) {
        fs::path vendored = contentRoot / asset.vendoredSourcePath;
        if (asset.vendoredSourcePath.empty() || !fs::exists(vendored, ec)) return "";
        src = vendored;
    }

    StarAsset rebuilt = RebuildFromSource(asset, fs::absolute(src, ec), folder, contentRoot, starAssetPath, false);
    return SaveAndRefresh(rebuilt, starAssetPath) ? starAssetPath : "";
}

std::string ReimportFromFile(const std::string& starAssetPath, const std::string& newSourcePath) {
    BeginImportMessages();
    StarAsset asset;
    if (!StarAsset::LoadFromFile(starAssetPath, asset)) return "";

    fs::path contentRoot = fs::path(Project::Get().GetRootPath()) / "Content";
    fs::path folder = fs::path(starAssetPath).parent_path();

    std::error_code ec;
    fs::path absoluteSrc = fs::absolute(fs::path(newSourcePath), ec);
    if (ec) absoluteSrc = fs::path(newSourcePath);
    if (!fs::exists(absoluteSrc, ec)) return "";

    if (!asset.vendoredSourcePath.empty()) {
        std::error_code rmEc;
        for (const fs::path& stale : SourceVendoring::PlanRemoval(contentRoot, { fs::path(starAssetPath) })) {
            fs::remove_all(stale, rmEc);
        }
    }

    StarAsset rebuilt = RebuildFromSource(asset, absoluteSrc, folder, contentRoot, starAssetPath, true);
    return SaveAndRefresh(rebuilt, starAssetPath) ? starAssetPath : "";
}

}
