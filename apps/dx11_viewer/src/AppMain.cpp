#include "GpuHairViewer.h"
#ifdef HAIRGPU_EMBEDDED_EXPERIMENT
#include "ExperimentEntry.h"
#include <iostream>
#include <string_view>
#endif

#include "hairgpu/AssetIO.h"
#include "hairgpu/Types.h"
#include "hairgpu/Validation.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

namespace
{
    constexpr uint32_t kGuideCount = 4000u;
    constexpr uint32_t kFollowersPerGuide = 24u;
    constexpr uint32_t kDisplayStrandCount = 100000u;
    constexpr uint32_t kParticlesPerStrand = 128u;
    constexpr uint32_t kSolverIterations = 6u;
    constexpr uint32_t kGroupsPerBlock = 32u;
    constexpr uint32_t kGroupsPerGuide = kParticlesPerStrand - 1u;
    constexpr float kReferenceLengthMeters = 0.50f;
    constexpr char kTopologyMagic[8] = { 'H', 'G', 'P', 'U', 'T', 'O', 'P', '1' };
    // Embedded deployment marker. FORCE_APPLY_V9 verifies this exact ASCII
    // string in the built executable before launching it.
    [[maybe_unused]] constexpr char kHairGpuBuildMarker[] =
        "HAIRGPU_BUILD_V9_20260724_FORCE_APPLIED";

    static_assert(kGuideCount * (kFollowersPerGuide + 1u) == kDisplayStrandCount,
                  "The canonical frozen source must contain exactly 100,000 strands.");

#pragma pack(push, 1)
    struct CanonicalTopologyHeader
    {
        char magic[8] = {};
        uint32_t formatVersion = 1u;
        uint32_t guideStrandCount = 0u;
        uint32_t followerStrandCount = 0u;
        uint32_t displayStrandCount = 0u;
        uint32_t particlesPerStrand = 0u;
        uint32_t groupsPerGuide = 0u;
        uint32_t groupsPerBlock = 0u;
        uint32_t guideGroupCount = 0u;
        uint32_t blockCount = 0u;
        uint64_t topologyHash = 0u;
    };

    struct CanonicalGuideTopologyRecord
    {
        uint32_t guideIndex = 0u;
        uint32_t firstGroup = 0u;
        uint32_t groupCount = 0u;
        uint32_t firstBlock = 0u;
        uint32_t blockCount = 0u;
    };
#pragma pack(pop)

    bool ArgumentEquals(int index, const wchar_t* expected)
    {
        return index >= 0 && index < __argc && __wargv[index] != nullptr &&
               std::wstring(__wargv[index]) == expected;
    }

    uint64_t Fnv1a64(const void* data, size_t size, uint64_t hash = 1469598103934665603ull)
    {
        const auto* bytes = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < size; ++i)
        {
            hash ^= bytes[i];
            hash *= 1099511628211ull;
        }
        return hash;
    }

    std::filesystem::path ResolveBundleMember(
        const std::filesystem::path& root,
        const std::filesystem::path& nested,
        const std::filesystem::path& flat)
    {
        const std::filesystem::path nestedPath = root / nested;
        if (std::filesystem::is_regular_file(nestedPath))
        {
            return nestedPath;
        }
        return root / flat;
    }

    bool WriteCanonicalTopology(const std::filesystem::path& outputPath)
    {
        const uint32_t blocksPerGuide =
            (kGroupsPerGuide + kGroupsPerBlock - 1u) / kGroupsPerBlock;
        const uint64_t totalGroups64 =
            static_cast<uint64_t>(kGuideCount) * kGroupsPerGuide;
        const uint64_t totalBlocks64 =
            static_cast<uint64_t>(kGuideCount) * blocksPerGuide;
        if (totalGroups64 > std::numeric_limits<uint32_t>::max() ||
            totalBlocks64 > std::numeric_limits<uint32_t>::max())
        {
            return false;
        }

        std::vector<CanonicalGuideTopologyRecord> records;
        records.reserve(kGuideCount);
        for (uint32_t guide = 0u; guide < kGuideCount; ++guide)
        {
            CanonicalGuideTopologyRecord record;
            record.guideIndex = guide;
            record.firstGroup = guide * kGroupsPerGuide;
            record.groupCount = kGroupsPerGuide;
            record.firstBlock = guide * blocksPerGuide;
            record.blockCount = blocksPerGuide;
            records.push_back(record);
        }

        CanonicalTopologyHeader header;
        std::memcpy(header.magic, kTopologyMagic, sizeof(kTopologyMagic));
        header.formatVersion = 1u;
        header.guideStrandCount = kGuideCount;
        header.followerStrandCount = kGuideCount * kFollowersPerGuide;
        header.displayStrandCount = kDisplayStrandCount;
        header.particlesPerStrand = kParticlesPerStrand;
        header.groupsPerGuide = kGroupsPerGuide;
        header.groupsPerBlock = kGroupsPerBlock;
        header.guideGroupCount = static_cast<uint32_t>(totalGroups64);
        header.blockCount = static_cast<uint32_t>(totalBlocks64);
        header.topologyHash = Fnv1a64(records.data(), records.size() * sizeof(records.front()));

        std::ofstream output(outputPath, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            return false;
        }
        output.write(reinterpret_cast<const char*>(&header), sizeof(header));
        output.write(reinterpret_cast<const char*>(records.data()),
                     static_cast<std::streamsize>(records.size() * sizeof(records.front())));
        output.flush();
        return output.good();
    }

    bool WriteExploratoryTopology(const std::filesystem::path& outputPath, uint32_t guides, uint32_t followers, uint32_t particles)
    {
        const uint32_t blocksPerGuide =
            ((particles - 1u) + kGroupsPerBlock - 1u) / kGroupsPerBlock;
        const uint64_t totalGroups64 =
            static_cast<uint64_t>(guides) * (particles - 1u);
        const uint64_t totalBlocks64 =
            static_cast<uint64_t>(guides) * blocksPerGuide;
        if (totalGroups64 > std::numeric_limits<uint32_t>::max() ||
            totalBlocks64 > std::numeric_limits<uint32_t>::max())
        {
            return false;
        }

        std::vector<CanonicalGuideTopologyRecord> records;
        records.reserve(guides);
        for (uint32_t guide = 0u; guide < guides; ++guide)
        {
            CanonicalGuideTopologyRecord record;
            record.guideIndex = guide;
            record.firstGroup = guide * (particles - 1u);
            record.groupCount = (particles - 1u);
            record.firstBlock = guide * blocksPerGuide;
            record.blockCount = blocksPerGuide;
            records.push_back(record);
        }

        CanonicalTopologyHeader header;
        std::memcpy(header.magic, kTopologyMagic, sizeof(kTopologyMagic));
        header.formatVersion = 1u;
        header.guideStrandCount = guides;
        header.followerStrandCount = guides * followers;
        header.displayStrandCount = (guides * (followers + 1u));
        header.particlesPerStrand = particles;
        header.groupsPerGuide = (particles - 1u);
        header.groupsPerBlock = kGroupsPerBlock;
        header.guideGroupCount = static_cast<uint32_t>(totalGroups64);
        header.blockCount = static_cast<uint32_t>(totalBlocks64);
        header.topologyHash = Fnv1a64(records.data(), records.size() * sizeof(records.front()));

        std::ofstream output(outputPath, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            return false;
        }
        output.write(reinterpret_cast<const char*>(&header), sizeof(header));
        output.write(reinterpret_cast<const char*>(records.data()),
                     static_cast<std::streamsize>(records.size() * sizeof(records.front())));
        output.flush();
        return output.good();
    }

    bool WriteGeneratorSettings(const std::filesystem::path& outputPath)
    {
        std::ofstream output(outputPath, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            return false;
        }
        output
            << "{\n"
            << "  \"schemaVersion\": \"novelty01-generator-settings-v1\",\n"
            << "  \"guideStrandCount\": " << kGuideCount << ",\n"
            << "  \"followersPerGuide\": " << kFollowersPerGuide << ",\n"
            << "  \"displayStrandCount\": " << kDisplayStrandCount << ",\n"
            << "  \"particlesPerStrand\": " << kParticlesPerStrand << ",\n"
            << "  \"solverIterations\": " << kSolverIterations << ",\n"
            << "  \"groupsPerBlock\": " << kGroupsPerBlock << ",\n"
            << "  \"maskSourceMode\": \"Procedural\",\n"
            << "  \"editStackApplied\": false\n"
            << "}\n";
        output.flush();
        return output.good();
    }

    bool TextContainsKeyValue(const std::string& text,
                              const std::string& key,
                              const std::string& value)
    {
        const std::string quotedKey = "\"" + key + "\"";
        const size_t keyPosition = text.find(quotedKey);
        if (keyPosition == std::string::npos)
        {
            return false;
        }
        const size_t colon = text.find(':', keyPosition + quotedKey.size());
        if (colon == std::string::npos)
        {
            return false;
        }
        const size_t valuePosition = text.find(value, colon + 1u);
        return valuePosition != std::string::npos;
    }

    int ValidateCanonicalFrozenSource(const std::filesystem::path& root)
    {
        const std::filesystem::path assetPath = ResolveBundleMember(
            root, L"asset/novelty01_100k.hairbin", L"novelty01_100k.hairbin");
        const std::filesystem::path topologyPath = ResolveBundleMember(
            root, L"topology/novelty01_100k_topology.bin", L"novelty01_100k_topology.bin");
        const std::filesystem::path settingsPath = ResolveBundleMember(
            root, L"settings/generator_settings.json", L"generator_settings.json");

        hairgpu::HairAsset asset;
        std::string error;
        if (!hairgpu::LoadHairAssetFromHairBinary(assetPath, asset, error))
        {
            return 71;
        }
        if (asset.guideStrandCount != kGuideCount ||
            asset.followerStrandCount != kGuideCount * kFollowersPerGuide ||
            asset.particlesPerStrand != kParticlesPerStrand ||
            asset.strands.size() != kDisplayStrandCount ||
            asset.restPoints.size() !=
                static_cast<size_t>(kDisplayStrandCount) * kParticlesPerStrand ||
            asset.pointWidths.size() != asset.restPoints.size() ||
            asset.materials.size() != asset.strands.size() ||
            asset.rootBindings.size() != asset.strands.size() ||
            asset.followData.size() != asset.strands.size())
        {
            return 72;
        }

        std::ifstream topology(topologyPath, std::ios::binary);
        CanonicalTopologyHeader header;
        if (!topology.read(reinterpret_cast<char*>(&header), sizeof(header)))
        {
            return 73;
        }
        if (std::memcmp(header.magic, kTopologyMagic, sizeof(kTopologyMagic)) != 0 ||
            header.formatVersion != 1u ||
            header.guideStrandCount != kGuideCount ||
            header.followerStrandCount != kGuideCount * kFollowersPerGuide ||
            header.displayStrandCount != kDisplayStrandCount ||
            header.particlesPerStrand != kParticlesPerStrand ||
            header.groupsPerGuide != kGroupsPerGuide ||
            header.groupsPerBlock != kGroupsPerBlock)
        {
            return 74;
        }
        std::vector<CanonicalGuideTopologyRecord> records(kGuideCount);
        if (!topology.read(reinterpret_cast<char*>(records.data()),
                           static_cast<std::streamsize>(records.size() * sizeof(records.front()))))
        {
            return 75;
        }
        const uint64_t observedHash =
            Fnv1a64(records.data(), records.size() * sizeof(records.front()));
        if (observedHash != header.topologyHash)
        {
            return 76;
        }
        topology.peek();
        if (!topology.eof())
        {
            return 77;
        }

        std::ifstream settings(settingsPath, std::ios::binary);
        if (!settings)
        {
            return 78;
        }
        const std::string text{
            std::istreambuf_iterator<char>{settings},
            std::istreambuf_iterator<char>{}};
        if (!TextContainsKeyValue(text, "schemaVersion", "\"novelty01-generator-settings-v1\"") ||
            !TextContainsKeyValue(text, "guideStrandCount", "4000") ||
            !TextContainsKeyValue(text, "followersPerGuide", "24") ||
            !TextContainsKeyValue(text, "displayStrandCount", "100000") ||
            !TextContainsKeyValue(text, "particlesPerStrand", "128") ||
            !TextContainsKeyValue(text, "solverIterations", "6") ||
            !TextContainsKeyValue(text, "groupsPerBlock", "32") ||
            !TextContainsKeyValue(text, "maskSourceMode", "\"Procedural\"") ||
            !TextContainsKeyValue(text, "editStackApplied", "false"))
        {
            return 79;
        }
        return 0;
    }

    int ExportCanonicalFrozenSource(const std::filesystem::path& outputDirectory)
    {
        std::error_code errorCode;
        std::filesystem::create_directories(outputDirectory, errorCode);
        if (errorCode)
        {
            return 65;
        }

        hairgpu::SetSampleMaskOverridePaths(nullptr, nullptr);
        hairgpu::SetSampleMaskSourceMode(hairgpu::SampleMaskSourceMode::Procedural);
        const float segmentLength =
            kReferenceLengthMeters / static_cast<float>(kParticlesPerStrand - 1u);
        const hairgpu::HairAsset asset = hairgpu::BuildSampleHybridHairAsset(
            kGuideCount,
            kFollowersPerGuide,
            kParticlesPerStrand,
            segmentLength);

        if (asset.guideStrandCount != kGuideCount ||
            asset.followerStrandCount != kGuideCount * kFollowersPerGuide ||
            asset.strands.size() != kDisplayStrandCount ||
            asset.particlesPerStrand != kParticlesPerStrand)
        {
            return 66;
        }

        std::string error;
        if (!hairgpu::SaveHairAssetToHairBinary(
                outputDirectory / L"novelty01_100k.hairbin", asset, error))
        {
            return 67;
        }
        if (!WriteCanonicalTopology(
                outputDirectory / L"novelty01_100k_topology.bin"))
        {
            return 68;
        }
        if (!WriteGeneratorSettings(outputDirectory / L"generator_settings.json"))
        {
            return 69;
        }
        const int validationResult = ValidateCanonicalFrozenSource(outputDirectory);
        return validationResult == 0 ? 0 : 70 + validationResult;
    }
    // Non-scalp synthetic suspended fiber patch, using the same contiguous
    // guide/follower topology and GPU solver, not a fabric constitutive model.
    hairgpu::HairAsset BuildExploratoryFiberPatch(uint32_t guides, uint32_t followers,
        uint32_t particles, float segmentLength)
    {
        hairgpu::HairAsset asset;
        asset.guideStrandCount = guides;
        asset.followerStrandCount = guides * followers;
        asset.particlesPerStrand = particles;
        asset.scalpMesh.positions = {{-0.30f,1.80f,-0.30f},{0.30f,1.80f,-0.30f},
            {0.30f,1.80f,0.30f},{-0.30f,1.80f,0.30f}};
        asset.scalpMesh.normals.assign(4u, hairgpu::Vec3(0.0f,-1.0f,0.0f));
        asset.scalpMesh.uvs = {{0.0f,0.0f},{1.0f,0.0f},{1.0f,1.0f},{0.0f,1.0f}};
        asset.scalpMesh.triangles = {{0u,1u,2u},{0u,2u,3u}};
        asset.scalpMesh.skinWeights.resize(4u);
        asset.scalpMesh.boneCount = 1u;
        const uint32_t grid = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<float>(guides))));
        const auto append = [&](uint32_t guide, int32_t follower)
        {
            float u = (static_cast<float>(guide % grid) + 0.5f) / static_cast<float>(grid);
            float v = (static_cast<float>(guide / grid) + 0.5f) / static_cast<float>(grid);
            if (follower >= 0)
            {
                const float angle = 6.2831853f * static_cast<float>(follower) / static_cast<float>(followers);
                const float spread = 0.20f / static_cast<float>(grid);
                u = std::clamp(u + spread * std::cos(angle), 0.0f, 1.0f);
                v = std::clamp(v + spread * std::sin(angle), 0.0f, 1.0f);
            }
            hairgpu::RootBinding binding;
            binding.rootUv = {u,v};
            if (u >= v)
            {
                binding.triangleIndex = 0u;
                binding.barycentric = {1.0f-u,u-v,v};
            }
            else
            {
                binding.triangleIndex = 1u;
                binding.barycentric = {1.0f-v,u,v-u};
            }
            hairgpu::StrandRange strand;
            strand.pointOffset = static_cast<uint32_t>(asset.restPoints.size());
            strand.pointCount = particles;
            strand.groupId = follower < 0 ? 0u : 1u;
            strand.flags = follower < 0 ? static_cast<uint32_t>(hairgpu::StrandFlags::Guide) : 0u;
            asset.strands.push_back(strand);
            asset.rootBindings.push_back(binding);
            hairgpu::FollowData follow;
            follow.parentGuide = follower < 0 ? -1 : static_cast<int32_t>(guide);
            follow.followWeight = 0.99f;
            follow.clumpWeight = 0.0f;
            follow.noiseWeight = 0.0f;
            asset.followData.push_back(follow);
            hairgpu::StrandMaterial material;
            material.rootWidth = 0.0008f;
            material.tipWidth = 0.0008f;
            asset.materials.push_back(material);
            for (uint32_t i = 0u; i < particles; ++i)
            {
                asset.restPoints.push_back({-0.30f + 0.60f*u,1.80f - segmentLength*static_cast<float>(i),-0.30f + 0.60f*v});
                asset.pointWidths.push_back(material.rootWidth);
            }
        };
        for (uint32_t guide = 0u; guide < guides; ++guide) append(guide,-1);
        for (uint32_t guide = 0u; guide < guides; ++guide)
            for (uint32_t f = 0u; f < followers; ++f) append(guide,static_cast<int32_t>(f));
        return asset;
    }

    // Two separated scalp meshes in one GPU HairAsset; one shared animation rig.
    hairgpu::HairAsset BuildExploratoryMultiScalp(uint32_t guides, uint32_t followers,
        uint32_t particles, float segmentLength, const hairgpu::WigParameters& wig, uint32_t characters)
    {
        if (wig.exploratoryShape == 4u)
            return BuildExploratoryFiberPatch(guides, followers, particles, segmentLength);
        if (characters == 1u)
            return hairgpu::BuildStaticWigHairAsset(guides, followers, particles, segmentLength, wig);
        const auto source = hairgpu::BuildStaticWigHairAsset(guides / characters, followers, particles, segmentLength, wig);
        hairgpu::HairAsset result;
        result.guideStrandCount = guides;
        result.followerStrandCount = guides * followers;
        result.particlesPerStrand = particles;
        result.scalpMesh.boneCount = source.scalpMesh.boneCount;
        const auto offset = [&](uint32_t ch) {
            return hairgpu::Vec3(static_cast<float>(ch) - 0.5f * static_cast<float>(characters - 1u), 0.0f, 0.0f);
        };
        for (uint32_t ch = 0u; ch < characters; ++ch)
        {
            const uint32_t vertexBase = static_cast<uint32_t>(result.scalpMesh.positions.size());
            for (const auto& p : source.scalpMesh.positions) result.scalpMesh.positions.push_back(p + offset(ch));
            result.scalpMesh.normals.insert(result.scalpMesh.normals.end(), source.scalpMesh.normals.begin(), source.scalpMesh.normals.end());
            result.scalpMesh.uvs.insert(result.scalpMesh.uvs.end(), source.scalpMesh.uvs.begin(), source.scalpMesh.uvs.end());
            result.scalpMesh.skinWeights.insert(result.scalpMesh.skinWeights.end(), source.scalpMesh.skinWeights.begin(), source.scalpMesh.skinWeights.end());
            for (const auto& t : source.scalpMesh.triangles)
                result.scalpMesh.triangles.push_back({t.a + vertexBase, t.b + vertexBase, t.c + vertexBase});
        }
        for (uint32_t pass = 0u; pass < 2u; ++pass)
        {
            const size_t first = pass == 0u ? 0u : source.guideStrandCount;
            const size_t stop = pass == 0u ? source.guideStrandCount : source.strands.size();
            for (uint32_t ch = 0u; ch < characters; ++ch)
            {
                for (size_t i = first; i < stop; ++i)
                {
                    auto strand = source.strands[i];
                    const uint32_t sourceOffset = strand.pointOffset;
                    strand.pointOffset = static_cast<uint32_t>(result.restPoints.size());
                    result.strands.push_back(strand);
                    for (uint32_t j = 0u; j < strand.pointCount; ++j)
                    {
                        result.restPoints.push_back(source.restPoints[sourceOffset + j] + offset(ch));
                        result.pointWidths.push_back(source.pointWidths[sourceOffset + j]);
                    }
                    auto binding = source.rootBindings[i];
                    binding.triangleIndex += ch * static_cast<uint32_t>(source.scalpMesh.triangles.size());
                    result.rootBindings.push_back(binding);
                    auto follow = source.followData[i];
                    if (follow.parentGuide >= 0) follow.parentGuide += static_cast<int32_t>(ch * source.guideStrandCount);
                    result.followData.push_back(follow);
                    result.materials.push_back(source.materials[i]);
                }
            }
        }
        return result;
    }

    // Separate CPU-only exploratory export/validation. Do not relax canonical export.
    int ExploratoryFrozenSource(bool generate)
    {
        if (__argc != 9) return 64;
        uint32_t values[6] = {};
        for (int i = 0; i < 6; ++i)
        {
            wchar_t* end = nullptr;
            const unsigned long n = std::wcstoul(__wargv[i + 3], &end, 10);
            if (end == __wargv[i + 3] || *end != L'\0' || n > 100000u) return 64;
            values[i] = static_cast<uint32_t>(n);
        }
        const uint32_t guides = values[0], followers = values[1], particles = values[2], lengthMm = values[3], shape = values[4], characters = values[5];
        const uint64_t strands = static_cast<uint64_t>(guides) * (followers + 1u);
        if (guides < 1u || guides > 4000u || followers < 1u || followers > 64u ||
            particles < 8u || particles > 128u || strands > 100000u ||
            strands * particles > 12800000u || lengthMm < 50u || lengthMm > 1500u || shape > 4u || (shape == 3u && particles < 32u) || characters < 1u || characters > 2u || guides % characters != 0u || (shape == 4u && characters != 1u)) return 64;
        const std::filesystem::path root(__wargv[2]);
        const auto assetPath = root / L"exploratory.hairbin";
        const auto topologyPath = root / L"exploratory_topology.bin";
        const auto settingsPath = root / L"generator_settings.json";
        std::string error;
        if (generate)
        {
            std::error_code ec;
            if (!std::filesystem::create_directories(root, ec) || ec) return 65;
            hairgpu::SetSampleMaskOverridePaths(nullptr, nullptr);
            hairgpu::SetSampleMaskSourceMode(hairgpu::SampleMaskSourceMode::Procedural);
            auto wig = hairgpu::DefaultWigParameters();
            wig.exploratoryShape = shape;
            const auto asset = BuildExploratoryMultiScalp(guides, followers, particles,
                static_cast<float>(lengthMm) / (1000.0f * static_cast<float>(particles - 1u)), wig, characters);
            if (!hairgpu::SaveHairAssetToHairBinary(assetPath, asset, error) ||
                !WriteExploratoryTopology(topologyPath, guides, followers, particles)) return 67;
            std::ofstream out(settingsPath);
            out << "{\"schemaVersion\":\"sgapt-exploratory-generator-v1\",\"guideStrandCount\":" << guides
                << ",\"followersPerGuide\":" << followers << ",\"displayStrandCount\":" << strands
                << ",\"particlesPerStrand\":" << particles << ",\"referenceLengthMm\":" << lengthMm
                << ",\"shape\":" << shape << ",\"characters\":" << characters << ",\"solverIterations\":6,\"groupsPerBlock\":32}\n";
            out.close();
            if (!out) return 69;
        }
        hairgpu::HairAsset asset;
        if (!hairgpu::LoadHairAssetFromHairBinary(assetPath, asset, error) ||
            asset.guideStrandCount != guides || asset.followerStrandCount != guides * followers ||
            asset.particlesPerStrand != particles || asset.strands.size() != strands ||
            asset.restPoints.size() != strands * particles ||
            asset.pointWidths.size() != asset.restPoints.size() ||
            asset.followData.size() != strands || asset.rootBindings.size() != strands) return 72;
        const auto report = hairgpu::ValidateHairAsset(asset);
        if (!report.valid || report.invalidGuidePrefixCount || report.invalidFollowerSuffixCount) return 72;
        if (shape == 4u && (asset.scalpMesh.positions.size() != 4u || asset.scalpMesh.triangles.size() != 2u)) return 72;
        if (characters > 1u)
        {
            if (asset.scalpMesh.triangles.size() % characters != 0u) return 72;
            const uint32_t guidesPerCharacter = guides / characters;
            const uint32_t trianglesPerCharacter = static_cast<uint32_t>(asset.scalpMesh.triangles.size()) / characters;
            if (trianglesPerCharacter == 0u) return 72;
            for (uint32_t i = 0u; i < strands; ++i)
            {
                const uint32_t ch = i < guides ? i / guidesPerCharacter : (i - guides) / (guidesPerCharacter * followers);
                if (asset.rootBindings[i].triangleIndex / trianglesPerCharacter != ch) return 72;
                if (i >= guides && (asset.followData[i].parentGuide < 0 ||
                    static_cast<uint32_t>(asset.followData[i].parentGuide) / guidesPerCharacter != ch)) return 72;
            }
        }
        std::ifstream in(topologyPath, std::ios::binary);
        CanonicalTopologyHeader header;
        const uint32_t groups = particles - 1u, blocks = (groups + kGroupsPerBlock - 1u) / kGroupsPerBlock;
        if (!in.read(reinterpret_cast<char*>(&header), sizeof(header)) ||
            std::memcmp(header.magic, kTopologyMagic, sizeof(kTopologyMagic)) != 0 ||
            header.formatVersion != 1u || header.guideStrandCount != guides ||
            header.followerStrandCount != guides * followers || header.displayStrandCount != strands ||
            header.particlesPerStrand != particles || header.groupsPerGuide != groups ||
            header.groupsPerBlock != kGroupsPerBlock || header.guideGroupCount != guides * groups ||
            header.blockCount != guides * blocks) return 74;
        std::vector<CanonicalGuideTopologyRecord> records(guides);
        if (!in.read(reinterpret_cast<char*>(records.data()), static_cast<std::streamsize>(records.size() * sizeof(records.front()))) ||
            Fnv1a64(records.data(), records.size() * sizeof(records.front())) != header.topologyHash) return 75;
        for (uint32_t i = 0; i < guides; ++i)
            if (records[i].guideIndex != i || records[i].firstGroup != i * groups ||
                records[i].groupCount != groups || records[i].firstBlock != i * blocks ||
                records[i].blockCount != blocks) return 76;
        in.peek();
        return in.eof() && std::filesystem::is_regular_file(settingsPath) ? 0 : 77;
    }

    struct LocalDebugCaptureOptions
    {
        bool enabled = false;
        bool autoCommit = false;
        bool push = false;
        uint32_t warmupFrames = 120u;
        uint32_t captureFrames = 1800u;
        std::wstring methodCode = L"DEV";
        std::wstring runName = L"local_debug";
        std::filesystem::path repositoryRoot;
        std::filesystem::path runDirectory;
    };

    void SetEnvironmentValue(const wchar_t* name, const std::wstring& value)
    {
        if (name != nullptr)
        {
            SetEnvironmentVariableW(name, value.c_str());
        }
    }

    uint32_t ParsePositiveUInt(const wchar_t* value, uint32_t fallback)
    {
        if (value == nullptr || *value == L'\0')
        {
            return fallback;
        }
        try
        {
            const unsigned long parsed = std::stoul(value);
            return parsed > 0ul ? static_cast<uint32_t>(parsed) : fallback;
        }
        catch (...)
        {
            return fallback;
        }
    }

    std::filesystem::path FindRepositoryRoot(std::filesystem::path start)
    {
        std::error_code ec;
        start = std::filesystem::absolute(start, ec);
        if (ec)
        {
            return {};
        }
        for (uint32_t depth = 0u; depth < 10u; ++depth)
        {
            if (std::filesystem::is_regular_file(start / L"HairSystem.sln", ec) &&
                std::filesystem::exists(start / L".git", ec))
            {
                return start;
            }
            const std::filesystem::path parent = start.parent_path();
            if (parent.empty() || parent == start)
            {
                break;
            }
            start = parent;
        }
        return {};
    }

    std::wstring BuildUtcRunDirectoryName()
    {
        SYSTEMTIME time = {};
        GetSystemTime(&time);
        std::wstringstream stream;
        stream << std::setfill(L'0')
               << std::setw(4) << time.wYear
               << std::setw(2) << time.wMonth
               << std::setw(2) << time.wDay
               << L'T'
               << std::setw(2) << time.wHour
               << std::setw(2) << time.wMinute
               << std::setw(2) << time.wSecond
               << L'Z'
               << L'_' << GetCurrentProcessId();
        return stream.str();
    }

    std::string JsonEscapeText(const std::string& value)
    {
        std::ostringstream stream;
        for (unsigned char ch : value)
        {
            switch (ch)
            {
            case '\\': stream << "\\\\"; break;
            case '"': stream << "\\\""; break;
            case '\n': stream << "\\n"; break;
            case '\r': stream << "\\r"; break;
            case '\t': stream << "\\t"; break;
            default:
                if (ch < 0x20u)
                {
                    stream << "\\u" << std::hex << std::setw(4)
                           << std::setfill('0') << static_cast<unsigned int>(ch)
                           << std::dec;
                }
                else
                {
                    stream << static_cast<char>(ch);
                }
                break;
            }
        }
        return stream.str();
    }

    bool WriteLatestRunPointer(const LocalDebugCaptureOptions& options)
    {
        const std::filesystem::path root = options.runDirectory.parent_path();
        const std::filesystem::path temporary = root / L"latest_run.json.tmp";
        const std::filesystem::path target = root / L"latest_run.json";
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output)
        {
            return false;
        }
        output << "{\n"
               << "  \"schemaVersion\": \"hairgpu-local-debug-latest-v1\",\n"
               << "  \"processId\": " << GetCurrentProcessId() << ",\n"
               << "  \"runDirectory\": \""
               << JsonEscapeText(options.runDirectory.u8string()) << "\",\n"
               << "  \"perSecondCsv\": \""
               << JsonEscapeText((options.runDirectory / L"local_debug_per_second.csv").u8string())
               << "\"\n"
               << "}\n";
        output.flush();
        output.close();
        std::error_code ec;
        std::filesystem::remove(target, ec);
        ec.clear();
        std::filesystem::rename(temporary, target, ec);
        return !ec;
    }

    bool WriteCaptureContext(
        const LocalDebugCaptureOptions& options,
        const std::filesystem::path& executablePath)
    {
        std::ofstream output(options.runDirectory / L"capture_context.json", std::ios::binary);
        if (!output)
        {
            return false;
        }
    #if defined(_DEBUG)
        constexpr const char* buildConfiguration = "Debug";
    #else
        constexpr const char* buildConfiguration = "Release";
    #endif
        output << "{\n"
               << "  \"schemaVersion\": \"hairgpu-local-debug-context-v1\",\n"
               << "  \"evidenceClass\": \"diagnostic_debugger\",\n"
               << "  \"formalEvidence\": false,\n"
               << "  \"launchMode\": \"visual_studio_local_debugger\",\n"
               << "  \"debuggerAttached\": " << (IsDebuggerPresent() ? "true" : "false") << ",\n"
               << "  \"buildConfiguration\": \"" << buildConfiguration << "\",\n"
               << "  \"platform\": \"x64\",\n"
               << "  \"warmupFrames\": " << options.warmupFrames << ",\n"
               << "  \"captureFrames\": " << options.captureFrames << ",\n"
               << "  \"methodCode\": \"" << JsonEscapeText(std::filesystem::path(options.methodCode).u8string()) << "\",\n"
               << "  \"guideCount\": " << kGuideCount << ",\n"
               << "  \"followersPerGuide\": " << kFollowersPerGuide << ",\n"
               << "  \"displayStrandCount\": " << kDisplayStrandCount << ",\n"
               << "  \"particlesPerStrand\": " << kParticlesPerStrand << ",\n"
               << "  \"solverIterations\": " << kSolverIterations << ",\n"
               << "  \"repositoryRoot\": \"" << JsonEscapeText(options.repositoryRoot.u8string()) << "\",\n"
               << "  \"runDirectory\": \"" << JsonEscapeText(options.runDirectory.u8string()) << "\",\n"
               << "  \"executable\": \"" << JsonEscapeText(executablePath.u8string()) << "\",\n"
               << "  \"automaticCommitRequested\": " << (options.autoCommit ? "true" : "false") << ",\n"
               << "  \"automaticPushRequested\": " << (options.push ? "true" : "false") << ",\n"
               << "  \"warning\": \"Debugger data is diagnostic and must not be used as formal paper evidence.\"\n"
               << "}\n";
        const bool contextWritten = output.good();
        output.close();

        // HAIRGPU_F5_STOP_RECOVERY_V1: this sidecar is created before the Viewer
        // loop so Visual Studio Stop Debugging leaves an explicit interrupted Run.
        std::ofstream state(options.runDirectory / L"run_state.json", std::ios::binary | std::ios::trunc);
        if (state)
        {
            state << "{\n"
                  << "  \"schemaVersion\": \"hairgpu-local-debug-run-state-v1\",\n"
                  << "  \"status\": \"RUNNING\",\n"
                  << "  \"exitMode\": \"visual_studio_local_debugger\",\n"
                  << "  \"processId\": " << GetCurrentProcessId() << ",\n"
                  << "  \"formalEvidence\": false,\n"
                  << "  \"partialDataRecovered\": false\n"
                  << "}\n";
            state.flush();
        }
        return contextWritten && state.good();
    }

    std::wstring QuoteCommandLineArgument(const std::wstring& value)
    {
        std::wstring quoted = L"\"";
        size_t backslashCount = 0u;
        for (wchar_t ch : value)
        {
            if (ch == L'\\')
            {
                ++backslashCount;
                continue;
            }
            if (ch == L'"')
            {
                quoted.append(backslashCount * 2u + 1u, L'\\');
                quoted.push_back(L'"');
                backslashCount = 0u;
                continue;
            }
            quoted.append(backslashCount, L'\\');
            backslashCount = 0u;
            quoted.push_back(ch);
        }
        quoted.append(backslashCount * 2u, L'\\');
        quoted.push_back(L'"');
        return quoted;
    }

    bool LaunchAndWait(
        const std::wstring& commandLine,
        const std::filesystem::path& workingDirectory,
        DWORD& exitCode)
    {
        std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
        mutableCommand.push_back(L'\0');
        STARTUPINFOW startupInfo = {};
        startupInfo.cb = sizeof(startupInfo);
        PROCESS_INFORMATION processInfo = {};
        const BOOL created = CreateProcessW(
            nullptr,
            mutableCommand.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            workingDirectory.c_str(),
            &startupInfo,
            &processInfo);
        if (!created)
        {
            exitCode = GetLastError();
            return false;
        }
        WaitForSingleObject(processInfo.hProcess, INFINITE);
        DWORD childExitCode = 1u;
        GetExitCodeProcess(processInfo.hProcess, &childExitCode);
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
        exitCode = childExitCode;
        return true;
    }

    std::filesystem::path FindNativeLocalDebugReporter(const std::filesystem::path& repo)
    {
        wchar_t module[MAX_PATH] = {};
        const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
        if (!length || length >= MAX_PATH) return {};
#ifdef HAIRGPU_EMBEDDED_EXPERIMENT
        (void)repo;
        const auto reporter = std::filesystem::path(module);
#else
        const auto configuration = std::filesystem::path(module).parent_path().parent_path().filename();
        const auto reporter = repo / L"bin" / configuration / L"HairSystemExperiment" / L"HairSystemExperiment.exe";
#endif
        if (std::filesystem::is_regular_file(reporter)) return reporter;
        return {};
    }

    DWORD RunLocalDebugPostprocessor(
        const LocalDebugCaptureOptions& options,
        int viewerExitCode,
        bool recoverPartial = false)
    {
        const auto reporter = FindNativeLocalDebugReporter(options.repositoryRoot);
        if (reporter.empty())
        {
            std::ofstream error(options.runDirectory / L"POSTPROCESS_LAUNCH_ERROR.txt");
            error << "Native HairSystemExperiment.exe missing for Viewer configuration.\n";
            return ERROR_FILE_NOT_FOUND;
        }
        std::wstring arguments =
#ifdef HAIRGPU_EMBEDDED_EXPERIMENT
            L" --experiment-tool --local-debug-report" +
#else
            L" --local-debug-report" +
#endif
            std::wstring(L" --repo-root ") + QuoteCommandLineArgument(options.repositoryRoot.wstring()) +
            L" --run-dir " + QuoteCommandLineArgument(options.runDirectory.wstring()) +
            L" --run-name " + QuoteCommandLineArgument(options.runName) +
            L" --viewer-exit-code " + std::to_wstring(viewerExitCode);
        if (options.autoCommit) arguments += L" --auto-commit";
        if (options.push) arguments += L" --push";
        if (recoverPartial) arguments += L" --recover-partial";
        DWORD exitCode = 1u;
        if (LaunchAndWait(QuoteCommandLineArgument(reporter.wstring()) + arguments, options.repositoryRoot, exitCode))
            return exitCode;
        std::ofstream error(options.runDirectory / L"POSTPROCESS_LAUNCH_ERROR.txt");
        error << "Failed to start native postprocessor. Win32 error: " << exitCode << "\n";
        return exitCode;
    }

    bool LaunchDetachedProcess(
        const std::wstring& commandLine,
        const std::filesystem::path& workingDirectory,
        DWORD& processId,
        DWORD& errorCode)
    {
        auto tryCreate = [&](DWORD creationFlags, PROCESS_INFORMATION& processInfo) -> BOOL
        {
            std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
            mutableCommand.push_back(L'\0');
            STARTUPINFOW startupInfo = {};
            startupInfo.cb = sizeof(startupInfo);
            return CreateProcessW(
                nullptr,
                mutableCommand.data(),
                nullptr,
                nullptr,
                FALSE,
                creationFlags,
                nullptr,
                workingDirectory.c_str(),
                &startupInfo,
                &processInfo);
        };

        PROCESS_INFORMATION processInfo = {};
        const DWORD detachedFlags =
            DETACHED_PROCESS |
            CREATE_NEW_PROCESS_GROUP |
            CREATE_NO_WINDOW |
            CREATE_BREAKAWAY_FROM_JOB;
        BOOL created = tryCreate(detachedFlags, processInfo);
        if (!created && GetLastError() == ERROR_ACCESS_DENIED)
        {
            // Some debugger jobs do not allow explicit breakaway.  Retry detached;
            // next-start recovery remains the fallback if Visual Studio still owns
            // the child process tree.
            processInfo = {};
            created = tryCreate(
                DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_NO_WINDOW,
                processInfo);
        }
        if (!created)
        {
            processId = 0u;
            errorCode = GetLastError();
            return false;
        }

        processId = processInfo.dwProcessId;
        errorCode = ERROR_SUCCESS;
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
        return true;
    }

    bool LaunchLocalDebugStopWatcher(const LocalDebugCaptureOptions& options)
    {
        const auto reporter = FindNativeLocalDebugReporter(options.repositoryRoot);
        if (reporter.empty())
        {
            std::ofstream error(options.runDirectory / L"WATCHER_LAUNCH_ERROR.txt");
            error << "Native HairSystemExperiment.exe missing for Viewer configuration.\n";
            return false;
        }
        std::wstring arguments =
#ifdef HAIRGPU_EMBEDDED_EXPERIMENT
            L" --experiment-tool --local-debug-report" +
#else
            L" --local-debug-report" +
#endif
            std::wstring(L" --repo-root ") + QuoteCommandLineArgument(options.repositoryRoot.wstring()) +
            L" --run-dir " + QuoteCommandLineArgument(options.runDirectory.wstring()) +
            L" --run-name " + QuoteCommandLineArgument(options.runName) +
            L" --viewer-exit-code 143" +
            L" --watch-pid " + std::to_wstring(GetCurrentProcessId()) +
            L" --watch-timeout-seconds 0";
        if (options.autoCommit) arguments += L" --auto-commit";
        if (options.push) arguments += L" --push";
        DWORD watcherPid = 0u, launchError = ERROR_SUCCESS;
        const bool launched = LaunchDetachedProcess(QuoteCommandLineArgument(reporter.wstring()) + arguments,
            options.repositoryRoot, watcherPid, launchError);
        std::ofstream status(options.runDirectory / L"watcher_launch_status.json", std::ios::binary | std::ios::trunc);
        if (status)
        {
            status << "{\n"
                   << "  \"schemaVersion\": \"hairgpu-local-debug-watcher-v1\",\n"
                   << "  \"launched\": " << (launched ? "true" : "false") << ",\n"
                   << "  \"viewerProcessId\": " << GetCurrentProcessId() << ",\n"
                   << "  \"watcherProcessId\": " << watcherPid << ",\n"
                   << "  \"finalLaunchError\": " << launchError << "\n"
                   << "}\n";
            status.flush();
        }
        if (!launched)
        {
            std::ofstream error(options.runDirectory / L"WATCHER_LAUNCH_ERROR.txt");
            error << "Failed to launch native watcher. Win32 error: " << launchError << "\n";
        }
        return launched;
    }

    // HAIRGPU_F5_STOP_RECOVERY_V1: recover runs killed by Visual Studio's
    // Stop Debugging button.  A still-running PID is never touched.
    bool TextFileContains(const std::filesystem::path& path, const char* token)
    {
        std::ifstream input(path, std::ios::binary);
        if (!input)
        {
            return false;
        }
        const std::string text{
            std::istreambuf_iterator<char>{input},
            std::istreambuf_iterator<char>{}};
        return token != nullptr && text.find(token) != std::string::npos;
    }

    bool PostprocessCompletedSuccessfully(const std::filesystem::path& runDirectory)
    {
        const std::filesystem::path statusPath =
            runDirectory / L"postprocess_status.json";
        if (!std::filesystem::is_regular_file(statusPath))
        {
            return false;
        }
        // A previous failed watcher must remain recoverable on the next F5 launch.
        // Presence alone is not success; inspect the explicit JSON value.
        return TextFileContains(statusPath, "\"success\": true") ||
               TextFileContains(statusPath, "\"success\":true");
    }

    DWORD ProcessIdFromRunDirectory(const std::filesystem::path& runDirectory)
    {
        const std::wstring name = runDirectory.filename().wstring();
        const size_t separator = name.find_last_of(L'_');
        if (separator == std::wstring::npos || separator + 1u >= name.size())
        {
            return 0u;
        }
        try
        {
            const unsigned long parsed = std::stoul(name.substr(separator + 1u));
            return parsed <= MAXDWORD ? static_cast<DWORD>(parsed) : 0u;
        }
        catch (...)
        {
            return 0u;
        }
    }

    bool IsProcessStillRunning(DWORD processId)
    {
        if (processId == 0u || processId == GetCurrentProcessId())
        {
            return false;
        }
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
        if (!process)
        {
            return false;
        }
        DWORD exitCode = 0u;
        const bool running = GetExitCodeProcess(process, &exitCode) && exitCode == STILL_ACTIVE;
        CloseHandle(process);
        return running;
    }

    void RecoverInterruptedLocalDebugRuns(const std::filesystem::path& repositoryRoot)
    {
        const std::filesystem::path root =
            repositoryRoot / L"results" / L"committed" / L"local_debug";
        std::error_code ec;
        if (!std::filesystem::is_directory(root, ec) || ec)
        {
            return;
        }

        for (const std::filesystem::directory_entry& entry :
             std::filesystem::directory_iterator(root, ec))
        {
            if (ec || !entry.is_directory())
            {
                continue;
            }
            const std::filesystem::path runDirectory = entry.path();
            const std::filesystem::path statePath = runDirectory / L"run_state.json";
            const std::filesystem::path partialCsv =
                runDirectory / L"local_debug_frames.partial.csv";
            const auto finalCsv = runDirectory / L"local_debug_frames.csv";
            const bool unfinished = TextFileContains(statePath, "\"status\": \"RUNNING\"") ||
                TextFileContains(statePath, "\"status\":\"RUNNING\"") ||
                TextFileContains(statePath, "\"status\":\"INTERRUPTED\"") ||
                TextFileContains(statePath, "\"status\":\"COMPLETE\"");
            if (!unfinished ||
                (!std::filesystem::is_regular_file(partialCsv) && !std::filesystem::is_regular_file(finalCsv)) ||
                PostprocessCompletedSuccessfully(runDirectory))
            {
                continue;
            }
            if (IsProcessStillRunning(ProcessIdFromRunDirectory(runDirectory)))
            {
                continue;
            }

            LocalDebugCaptureOptions recovery;
            recovery.repositoryRoot = repositoryRoot;
            recovery.runDirectory = runDirectory;
            recovery.runName = L"local_debug";
            const DWORD recoveryExitCode =
                RunLocalDebugPostprocessor(recovery, 143, std::filesystem::is_regular_file(partialCsv));
            if (recoveryExitCode == 0u) continue;
            std::ofstream status(
                runDirectory / L"RECOVERY_LAUNCH_STATUS.txt",
                std::ios::binary | std::ios::trunc);
            if (status)
            {
                status << "recoverPartialExitCode=" << recoveryExitCode << "\n";
            }
        }
    }

    bool ConfigureCommandLineAndLocalCapture(
        const std::filesystem::path& executablePath,
        LocalDebugCaptureOptions& options)
    {
        bool explicitlyDisabled = false;
        for (int index = 1; index < __argc; ++index)
        {
            const std::wstring argument = __wargv[index] ? __wargv[index] : L"";
            auto nextValue = [&]() -> const wchar_t*
            {
                return (index + 1 < __argc && __wargv[index + 1]) ? __wargv[++index] : L"";
            };

            if (argument == L"--start-paused")
                SetEnvironmentValue(L"HAIRGPU_START_PAUSED", L"1");
            else if (argument == L"--visual-validation")
                SetEnvironmentValue(L"HAIRGPU_VISUAL_VALIDATION", L"1");
            else if (argument == L"--experiment-config")
                SetEnvironmentValue(L"HAIRGPU_CASE_JSON", nextValue());
            else if (argument == L"--max-frames")
                SetEnvironmentValue(L"HAIRGPU_MAX_FRAMES", nextValue());
            else if (argument == L"--render-mode")
                SetEnvironmentValue(L"HAIRGPU_RENDER_MODE", nextValue());
            else if (argument == L"--self-collision")
                SetEnvironmentValue(L"HAIRGPU_SELF_COLLISION", nextValue());
            else if (argument == L"--guides-only")
                SetEnvironmentValue(L"HAIRGPU_GUIDES_ONLY", nextValue());
            else if (argument == L"--local-capture")
            {
                options.enabled = true;
                explicitlyDisabled = false;
            }
            else if (argument == L"--no-local-capture")
            {
                options.enabled = false;
                explicitlyDisabled = true;
            }
            else if (argument == L"--local-capture-warmup")
                options.warmupFrames = ParsePositiveUInt(nextValue(), options.warmupFrames);
            else if (argument == L"--local-capture-frames")
                options.captureFrames = ParsePositiveUInt(nextValue(), options.captureFrames);
            else if (argument == L"--local-capture-method")
                options.methodCode = nextValue();
            else if (argument == L"--local-capture-autocommit")
                options.autoCommit = true;
            else if (argument == L"--local-capture-push")
            {
                options.autoCommit = true;
                options.push = true;
            }
        }

        if (!options.enabled || explicitlyDisabled)
        {
            return true;
        }

        options.repositoryRoot = FindRepositoryRoot(executablePath.parent_path());
        if (options.repositoryRoot.empty())
        {
            return false;
        }
        options.runDirectory =
            options.repositoryRoot / L"results" / L"committed" / L"local_debug" /
            BuildUtcRunDirectoryName();
        std::error_code ec;
        std::filesystem::create_directories(options.runDirectory, ec);
        if (ec)
        {
            return false;
        }

        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_CAPTURE", L"1");
        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_WARMUP_FRAMES", std::to_wstring(options.warmupFrames));
        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_CAPTURE_FRAMES", std::to_wstring(options.captureFrames));
        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_METHOD", options.methodCode);
        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_RUN_NAME", options.runName);
        SetEnvironmentValue(
            L"HAIRGPU_MAX_FRAMES",
            std::to_wstring(options.warmupFrames + options.captureFrames));
        SetEnvironmentValue(L"HAIRGPU_AUTO_TELEMETRY", L"1");
        SetEnvironmentValue(L"HAIRGPU_TELEMETRY_DIR", options.runDirectory.wstring());
        SetEnvironmentValue(L"HAIRGPU_TELEMETRY_RUN_NAME", options.runName);
        SetEnvironmentValue(L"HAIRGPU_LOCAL_DEBUG_EVIDENCE_CLASS", L"diagnostic_debugger");
        if (!WriteCaptureContext(options, executablePath) ||
            !WriteLatestRunPointer(options))
        {
            return false;
        }

        // The detached watcher survives Visual Studio Stop Debugging and promotes
        // the flushed partial streams immediately.  RecoverInterruptedLocalDebugRuns
        // remains a second-start fallback when the host blocks process breakaway.
        LaunchLocalDebugStopWatcher(options);
        return true;
    }


}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    wchar_t modulePath[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, modulePath, MAX_PATH);
    const std::filesystem::path executablePath(modulePath);
    const std::filesystem::path exeDir = executablePath.parent_path();

    const std::filesystem::path repositoryRoot = FindRepositoryRoot(exeDir);
    // Command-line asset export/validation and explicit no-capture runs must not
    // launch the legacy Python debugger recovery before experiment startup.
    const bool utilityMode =
        ArgumentEquals(1, L"--export-frozen-source") ||
        ArgumentEquals(1, L"--validate-frozen-source") ||
        ArgumentEquals(1, L"--export-exploratory-source") ||
        ArgumentEquals(1, L"--validate-exploratory-source") ||
        ArgumentEquals(1, L"--formal-run") ||
        ArgumentEquals(1, L"--native-self-test") ||
        ArgumentEquals(1, L"--shader-self-test");
    bool noCapture = false;
    for (int i = 1; i < __argc; ++i)
    {
        if (ArgumentEquals(i, L"--no-local-capture")) noCapture = true;
        if (ArgumentEquals(i, L"--local-capture")) noCapture = false;
    }
    if (!repositoryRoot.empty() && !utilityMode && !noCapture)
    {
        RecoverInterruptedLocalDebugRuns(repositoryRoot);
    }

    LocalDebugCaptureOptions localCapture;
    if (!ConfigureCommandLineAndLocalCapture(executablePath, localCapture))
    {
        MessageBoxW(
            nullptr,
            L"Local debugger capture could not locate the repository or create its output directory.",
            L"HairSystem Local Capture Failure",
            MB_OK | MB_ICONERROR);
        return 81;
    }

    SetCurrentDirectoryW(exeDir.c_str());

    if (ArgumentEquals(1, L"--export-exploratory-source")) return ExploratoryFrozenSource(true);
    if (ArgumentEquals(1, L"--validate-exploratory-source")) return ExploratoryFrozenSource(false);

    if (ArgumentEquals(1, L"--export-frozen-source"))
    {
        if (__argc != 3 || __wargv[2] == nullptr)
        {
            return 64;
        }
        return ExportCanonicalFrozenSource(std::filesystem::path(__wargv[2]));
    }

    if (ArgumentEquals(1, L"--validate-frozen-source"))
    {
        if (__argc != 3 || __wargv[2] == nullptr)
        {
            return 64;
        }
        return ValidateCanonicalFrozenSource(std::filesystem::path(__wargv[2]));
    }

    if (ArgumentEquals(1, L"--native-self-test"))
    {
        hairgpu::viewer::GpuHairViewer app;
        return app.RunNativeSelfTests();
    }

    if (ArgumentEquals(1, L"--shader-self-test"))
    {
        SetEnvironmentVariableW(L"HAIRGPU_SHADER_SELF_TEST", L"1");
        hairgpu::viewer::GpuHairViewer app;
        return app.Initialize(instance, SW_HIDE) ? 0 : 2;
    }

    hairgpu::viewer::GpuHairViewer app;
    if (!app.Initialize(instance, showCommand))
    {
        MessageBoxW(
            nullptr,
            L"GpuHairViewer::Initialize returned false.\r\n\r\n"
            L"Startup failed before the normal viewer loop began.\r\n"
            L"A startup diagnostic dialog should already have been shown.",
            L"Hair GPU Viewer Startup Failure",
            MB_OK | MB_ICONERROR);
        return 1;
    }

    const int viewerExitCode = app.Run();
    const bool streamFinalized = app.FinalizeLocalDebugStreaming();
    if (!localCapture.enabled)
    {
        return viewerExitCode;
    }
    if (!streamFinalized)
    {
        std::ofstream error(localCapture.runDirectory / L"STREAM_FINALIZE_ERROR.txt");
        error << "Local debugger partial streams could not be finalized.\n";
    }

    if (!app.ExportLocalDebugCapture(localCapture.runDirectory, localCapture.runName))
    {
        std::ofstream error(localCapture.runDirectory / L"TELEMETRY_EXPORT_ERROR.txt");
        error << "Viewer failed to export local debugger telemetry.\n";
        return viewerExitCode == 0 ? 89 : viewerExitCode;
    }

    const DWORD postprocessExitCode =
        RunLocalDebugPostprocessor(localCapture, viewerExitCode);
    if (postprocessExitCode != 0u && viewerExitCode == 0)
    {
        return 90;
    }
    return viewerExitCode;
}

#ifdef HAIRGPU_EMBEDDED_EXPERIMENT
// The optional development host uses the console CRT for reliable redirected
// stdout/stderr. The ordinary Windows-subsystem Viewer remains unchanged.
int wmain(int argc, wchar_t** argv)
{
    const std::wstring_view command = argc > 1 ? std::wstring_view(argv[1]) : std::wstring_view();
    // Existing foundation fixtures use ordinary child-process admission.
    if (command == L"--test-child-echo" || command == L"--test-child-fail" ||
        command == L"--test-child-sleep" || command == L"--test-child-environment" ||
        command == L"--test-child-process")
    {
        return experiment::runCommandLine(argc, argv);
    }
    if (command == L"--experiment-tool")
    {
        if (argc < 3) { std::cerr << "Missing embedded experiment command\n"; return 64; }
        const std::wstring_view tool = argv[2];
        // Until single-image formal provenance is ported, only nonformal
        // validation/planning and local debug processing are enabled.
        if (tool != L"--self-test" && tool != L"--source-contract-tests" &&
            tool != L"--native-formal-plan-self-test" && tool != L"--execution-admission-self-test" &&
            tool != L"--execution-admission-check-signature" && tool != L"--matrix-plan" &&
            tool != L"--qualification-plan" && tool != L"--sha256" && tool != L"--validate-json" &&
            tool != L"--method-settings" && tool != L"--shader-tree-sha256" && tool != L"--local-debug-report")
        {
            std::cerr << "INTEGRATED_FORMAL_NOT_ENABLED: command not enabled in development host\n";
            return 64;
        }
        std::vector<wchar_t*> nativeArgs;
        nativeArgs.reserve(static_cast<size_t>(argc));
        nativeArgs.push_back(argv[0]);
        for (int i = 2; i < argc; ++i) nativeArgs.push_back(argv[i]);
        nativeArgs.push_back(nullptr);
        return experiment::runCommandLine(argc - 1, nativeArgs.data());
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    GetStartupInfoW(&startup);
    const int show = (startup.dwFlags & STARTF_USESHOWWINDOW) ? startup.wShowWindow : SW_SHOWNORMAL;
    return wWinMain(GetModuleHandleW(nullptr), nullptr, GetCommandLineW(), show);
}
#endif
