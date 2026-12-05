// GpuHairViewer.cpp ordered part 17:
// Novelty 01 formal evidence, payload lifetime, dirty-range, and baseline layer.
// Included immediately after 16_segment_group_adaptive_payload_complete.inl.

    void GpuHairViewer::ExecuteNovelty01PreClassificationValidation()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;
        if ((runtime.featureMask &
             hairgpu::novelty01::Feature_PayloadOwnerCheck) == 0u)
        {
            return;
        }

        N01Constants constants = runtime.constants;
        constants.payloadGeneration = runtime.payloadReadIndex;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);

        ID3D11ShaderResourceView* srvs[5] =
        {
            runtime.cores.srv.Get(),
            runtime.extensions.srv.Get(),
            runtime.payloadOwners[runtime.payloadReadIndex].srv.Get(),
            nullptr,
            nullptr
        };
        ID3D11UnorderedAccessView* uavs[4] =
        {
            runtime.cores.uav.Get(),
            runtime.extensions.uav.Get(),
            nullptr,
            runtime.counters.uav.Get()
        };
        srvs[0] = nullptr;
        srvs[1] = nullptr;
        m_context->CSSetShaderResources(0u, 5u, srvs);
        m_context->CSSetUnorderedAccessViews(0u, 4u, uavs, nullptr);
        m_context->CSSetShader(
            runtime.validatePayloadOwnersCS.Get(), nullptr, 0u);
        m_context->Dispatch(
            N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    void GpuHairViewer::ExecuteNovelty01PostCompactionLifecycle()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;
        if ((runtime.featureMask &
             hairgpu::novelty01::Feature_PayloadOwnerCheck) == 0u)
        {
            return;
        }

        const uint32_t oldGeneration = runtime.payloadReadIndex;
        const uint32_t newGeneration = runtime.payloadGeneration;
        N01Constants constants = runtime.constants;
        constants.payloadGeneration = newGeneration;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);

        const auto bindLifecycle = [&](bool publish)
        {
            ID3D11ShaderResourceView* srvs[5] =
            {
                nullptr,
                nullptr,
                runtime.payloadOwners[oldGeneration].srv.Get(),
                publish ? runtime.dynamicList.srv.Get() : nullptr,
                nullptr
            };
            ID3D11UnorderedAccessView* uavs[4] =
            {
                runtime.cores.uav.Get(),
                runtime.extensions.uav.Get(),
                runtime.payloadOwners[newGeneration].uav.Get(),
                runtime.counters.uav.Get()
            };
            m_context->CSSetShaderResources(0u, 5u, srvs);
            m_context->CSSetUnorderedAccessViews(0u, 4u, uavs, nullptr);
        };

        bindLifecycle(false);
        m_context->CSSetShader(
            runtime.retirePayloadOwnersCS.Get(), nullptr, 0u);
        m_context->Dispatch(
            N01DispatchGroups(runtime.payloadCapacity, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());

        ID3D11Buffer* cb2 = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb2);
        bindLifecycle(true);
        m_context->CSSetShader(
            runtime.writePayloadOwnersCS.Get(), nullptr, 0u);
        if (runtime.indirectDispatchReady &&
            (runtime.featureMask & hairgpu::novelty01::Feature_OptionalPayload) != 0u &&
            (runtime.featureMask & hairgpu::novelty01::Feature_IndirectDispatch) != 0u)
            m_context->DispatchIndirect(runtime.indirectArguments.Get(), 0u);
        else
            m_context->Dispatch(N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    void GpuHairViewer::ExecuteNovelty01BuildGuideDirtyRanges(bool countDirtyGuides)
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;

        N01Constants constants = runtime.constants;
        constants.passKind = countDirtyGuides ? 1u : 0u;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);

        if (runtime.contiguousGuideGroups)
        {
            ID3D11ShaderResourceView* srvs[1] = { runtime.cores.srv.Get() };
            ID3D11UnorderedAccessView* uavs[5] =
            {
                runtime.guideDirtyRanges.uav.Get(), nullptr, nullptr, nullptr,
                runtime.counters.uav.Get()
            };
            m_context->CSSetShaderResources(0u, 1u, srvs);
            m_context->CSSetUnorderedAccessViews(0u, 5u, uavs, nullptr);
            m_context->CSSetShader(runtime.reduceGuideDirtyRangesCS.Get(), nullptr, 0u);
            m_context->Dispatch(m_asset.guideStrandCount, 1u, 1u);
            N01UnbindCompute(m_context.Get());
            return;
        }

        // Retain the scatter implementation for nonuniform layouts.
        {
            ID3D11UnorderedAccessView* uavs[5] =
            {
                runtime.guideDirtyRanges.uav.Get(),
                runtime.followerDirtyRanges.uav.Get(),
                runtime.renderDirtyRanges.uav.Get(),
                runtime.followerFlags.uav.Get(),
                runtime.counters.uav.Get()
            };
            m_context->CSSetUnorderedAccessViews(0u, 5u, uavs, nullptr);
            m_context->CSSetShader(
                runtime.clearGuideDirtyRangesCS.Get(), nullptr, 0u);
            m_context->Dispatch(
                N01DispatchGroups(m_asset.guideStrandCount, 64u), 1u, 1u);
            N01UnbindCompute(m_context.Get());
        }

        {
            ID3D11Buffer* localCb = runtime.constantBuffer.Get();
            m_context->CSSetConstantBuffers(0u, 1u, &localCb);
            ID3D11ShaderResourceView* srvs[4] =
            {
                runtime.cores.srv.Get(),
                m_followBuffer.srv.Get(),
                runtime.guideDirtyRanges.srv.Get(),
                nullptr
            };
            ID3D11UnorderedAccessView* uavs[5] =
            {
                runtime.guideDirtyRanges.uav.Get(),
                runtime.followerDirtyRanges.uav.Get(),
                runtime.renderDirtyRanges.uav.Get(),
                runtime.followerFlags.uav.Get(),
                runtime.counters.uav.Get()
            };
            srvs[2] = nullptr;
            m_context->CSSetShaderResources(0u, 4u, srvs);
            m_context->CSSetUnorderedAccessViews(0u, 5u, uavs, nullptr);
            m_context->CSSetShader(
                runtime.buildGuideDirtyRangesCS.Get(), nullptr, 0u);
            m_context->Dispatch(
                N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
            N01UnbindCompute(m_context.Get());
        }

    }

    void GpuHairViewer::ExecuteNovelty01DirtyRangePropagation()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready)
            return;
        Novelty01RuntimeState& runtime = *runtimePointer;
        // Rebuild after solving, then generate follower/render work once.
        ExecuteNovelty01BuildGuideDirtyRanges(true);

        {
            ID3D11Buffer* localCb = runtime.constantBuffer.Get();
            m_context->CSSetConstantBuffers(0u, 1u, &localCb);
            ID3D11ShaderResourceView* srvs[4] =
            {
                runtime.cores.srv.Get(),
                m_followBuffer.srv.Get(),
                runtime.guideDirtyRanges.srv.Get(),
                nullptr
            };
            ID3D11UnorderedAccessView* uavs[5] =
            {
                nullptr,
                runtime.followerDirtyRanges.uav.Get(),
                runtime.renderDirtyRanges.uav.Get(),
                runtime.followerFlags.uav.Get(),
                runtime.counters.uav.Get()
            };
            m_context->CSSetShaderResources(0u, 4u, srvs);
            m_context->CSSetUnorderedAccessViews(0u, 5u, uavs, nullptr);
            m_context->CSSetShader(
                runtime.propagateFollowerRenderRangesCS.Get(), nullptr, 0u);
            m_context->Dispatch(
                N01DispatchGroups(m_asset.followerStrandCount, 64u), 1u, 1u);
            N01UnbindCompute(m_context.Get());
        }

        {
            ID3D11Buffer* localCb = runtime.constantBuffer.Get();
            m_context->CSSetConstantBuffers(0u, 1u, &localCb);
            ID3D11ShaderResourceView* srvs[4] =
            {
                runtime.cores.srv.Get(),
                m_followBuffer.srv.Get(),
                runtime.guideDirtyRanges.srv.Get(),
                nullptr
            };
            ID3D11UnorderedAccessView* uavs[5] =
            if (!runtime.contiguousGuideGroups)
        {
                nullptr,
                nullptr,
                nullptr,
                nullptr,
                runtime.counters.uav.Get()
            };
            m_context->CSSetShaderResources(0u, 4u, srvs);
            m_context->CSSetUnorderedAccessViews(0u, 5u, uavs, nullptr);
            m_context->CSSetShader(
                runtime.finalizeGuideDirtyRangeCountersCS.Get(), nullptr, 0u);
            m_context->Dispatch(
                N01DispatchGroups(m_asset.guideStrandCount, 64u), 1u, 1u);
            N01UnbindCompute(m_context.Get());
        }
    }

    void GpuHairViewer::ExecuteNovelty01BuildIndirectArguments()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready ||
            !runtimePointer->indirectDispatchReady)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;
        if ((runtime.featureMask &
             hairgpu::novelty01::Feature_IndirectDispatch) == 0u)
        {
            return;
        }

        N01Constants constants = runtime.constants;
        constants.solverPhase = runtime.compactFollowerPoints ? 1u : 0u;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);
        // Indirect arguments read only t0 and write only u0; do not bind unrelated resources.
        ID3D11ShaderResourceView* srvs[1] = { runtime.counters.srv.Get() };
        ID3D11UnorderedAccessView* uavs[1] = { runtime.indirectArgumentsUav.Get() };
        m_context->CSSetShaderResources(0u, 1u, srvs);
        m_context->CSSetUnorderedAccessViews(0u, 1u, uavs, nullptr);
        m_context->CSSetShader(
            runtime.buildIndirectArgumentsCS.Get(), nullptr, 0u);
        m_context->Dispatch(1u, 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    void GpuHairViewer::ExecuteNovelty01B4MigrationBaseline()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready ||
            (runtimePointer->featureMask &
             hairgpu::novelty01::Feature_FixedGroupIndex) != 0u)
        {
            return;
        }

        Novelty01RuntimeState& runtime = *runtimePointer;
        N01Constants constants = runtime.constants;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);
        ID3D11ShaderResourceView* srvs[4] =
        {
            nullptr, // counters are accessed only via u3 in this pass
            runtime.dynamicList.srv.Get(),
            runtime.staticList.srv.Get(),
            runtime.cores.srv.Get()
        };
        ID3D11UnorderedAccessView* uavs[4] =
        {
            runtime.indirectArgumentsUav.Get(),
            runtime.migratingDynamicCores.uav.Get(),
            runtime.migratingStaticCores.uav.Get(),
            runtime.counters.uav.Get()
        };
        m_context->CSSetShaderResources(0u, 4u, srvs);
        m_context->CSSetUnorderedAccessViews(0u, 4u, uavs, nullptr);
        m_context->CSSetShader(
            runtime.migrateCoreBuffersCS.Get(), nullptr, 0u);
        m_context->Dispatch(
            N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    bool GpuHairViewer::RunNovelty01GroundTruth(float dt)
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready ||
            !runtimePointer->formalGroundTruthEnabled)
        {
            return false;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;
        if (!runtime.groundTruthPositions[0].buffer ||
            !runtime.groundTruthPositions[1].buffer ||
            !runtime.groundTruthPreviousPositions[0].buffer ||
            !runtime.groundTruthPreviousPositions[1].buffer)
        {
            return false;
        }

        const uint32_t proposalInputIndex = m_currentBufferIndex;
        m_context->CopyResource(
            runtime.groundTruthPositions[proposalInputIndex].buffer.Get(),
            m_positions[proposalInputIndex].buffer.Get());
        m_context->CopyResource(
            runtime.groundTruthPreviousPositions[proposalInputIndex].buffer.Get(),
            m_previousPositions[proposalInputIndex].buffer.Get());

        const uint32_t savedCurrentIndex = m_currentBufferIndex;
        const uint32_t savedFollowerPhase = m_runtimeFollowerUpdatePhase;
        const bool savedActiveSet = m_enableActiveSetRuntime;
        const auto savedTelemetry = m_noveltyTelemetry;

        for (uint32_t index = 0u; index < 2u; ++index)
        {
            std::swap(m_positions[index], runtime.groundTruthPositions[index]);
            std::swap(
                m_previousPositions[index],
                runtime.groundTruthPreviousPositions[index]);
        }
        std::swap(
            m_distanceLambdaBuffer,
            runtime.groundTruthDistanceLambdas);
        std::swap(
            m_bendLambdaBuffer,
            runtime.groundTruthBendLambdas);

        m_currentBufferIndex = savedCurrentIndex;
        m_enableActiveSetRuntime = false;

        const bool savedAuditSuppression = m_n01SuppressAppliedInputAudit;
        m_n01SuppressAppliedInputAudit = true;
        StepSimulation(dt);
        m_n01SuppressAppliedInputAudit = savedAuditSuppression;
        runtime.groundTruthOutputBufferIndex = m_currentBufferIndex;

        std::swap(
            m_bendLambdaBuffer,
            runtime.groundTruthBendLambdas);
        std::swap(
            m_distanceLambdaBuffer,
            runtime.groundTruthDistanceLambdas);
        for (uint32_t index = 0u; index < 2u; ++index)
        {
            std::swap(
                m_previousPositions[index],
                runtime.groundTruthPreviousPositions[index]);
            std::swap(m_positions[index], runtime.groundTruthPositions[index]);
        }

        m_currentBufferIndex = savedCurrentIndex;
        m_runtimeFollowerUpdatePhase = savedFollowerPhase;
        m_enableActiveSetRuntime = savedActiveSet;
        m_noveltyTelemetry = savedTelemetry;
        return true;
    }

    void GpuHairViewer::CompareNovelty01GroundTruth()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->formalGroundTruthValidThisFrame)
        {
            return;
        }

        Novelty01RuntimeState& runtime = *runtimePointer;
        N01Constants constants = runtime.constants;
        constants.solverPhase = runtime.sameFollowerReference ? 2u : 0u;
        constants.payloadGeneration = runtime.payloadReadIndex;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);

        ID3D11ShaderResourceView* srvs[6] =
        {
            m_positions[m_currentBufferIndex].srv.Get(),
            runtime.groundTruthPositions[
                runtime.groundTruthOutputBufferIndex].srv.Get(),
            runtime.usesResampledRestPositions
                ? runtime.proposalRestPositions.srv.Get()
                : m_restPositions.srv.Get(),
            runtime.groundTruthFollowerMap.srv.Get(),
            runtime.extensions.srv.Get(),
            runtime.payloadOwners[runtime.payloadReadIndex].srv.Get()
        };
        ID3D11UnorderedAccessView* uavs[3] =
        {
            runtime.groundTruthMetrics.uav.Get(),
            runtime.cores.uav.Get(),
            runtime.counters.uav.Get()
        };
        m_context->CSSetShaderResources(0u, 6u, srvs);
        m_context->CSSetUnorderedAccessViews(0u, 3u, uavs, nullptr);
        m_context->CSSetShader(
            runtime.compareGroundTruthCS.Get(), nullptr, 0u);
        m_context->Dispatch(
            N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    void GpuHairViewer::ValidateNovelty01FormalInvariants()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->ready)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;

        N01Constants constants = runtime.constants;
        constants.payloadGeneration = runtime.payloadReadIndex;
        m_context->UpdateSubresource(
            runtime.constantBuffer.Get(), 0u, nullptr, &constants, 0u, 0u);
        ID3D11Buffer* cb = runtime.constantBuffer.Get();
        m_context->CSSetConstantBuffers(0u, 1u, &cb);
        ID3D11ShaderResourceView* srvs[6] =
        {
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            runtime.extensions.srv.Get(),
            runtime.payloadOwners[runtime.payloadReadIndex].srv.Get()
        };
        ID3D11UnorderedAccessView* uavs[3] =
        {
            nullptr, // invariant kernel does not use the reference metric UAV
            runtime.cores.uav.Get(),
            runtime.counters.uav.Get()
        };
        m_context->CSSetShaderResources(0u, 6u, srvs);
        m_context->CSSetUnorderedAccessViews(0u, 3u, uavs, nullptr);
        m_context->CSSetShader(
            runtime.verifyInvariantsCS.Get(), nullptr, 0u);
        m_context->Dispatch(
            N01DispatchGroups(runtime.groupCount, 64u), 1u, 1u);
        N01UnbindCompute(m_context.Get());
    }

    void GpuHairViewer::ShutdownNovelty01Routed()
    {
        const N01RuntimePointer runtime = N01FindRuntime(this);
        if (runtime)
        {
            runtime->FlushFormalTelemetry();
            runtime->formalTelemetryRows.clear();
        }
        Shutdown();
        N01RuntimeInstances().erase(this);
    }

    void GpuHairViewer::CaptureNovelty01GuideTrajectory()
    {
        const auto runtime = N01FindRuntime(this);
        if (!runtime || !runtime->captureGuideTrajectory ||
            m_globalFrameIndex < m_experimentCase.warmupFrames ||
            (m_globalFrameIndex % 120u) != 0u) return;
        static_assert(sizeof(GpuParticle) == 16u);
        const uint64_t points64 = static_cast<uint64_t>(m_asset.guideStrandCount) * m_asset.particlesPerStrand;
        const uint64_t bytes64 = points64 * sizeof(GpuParticle);
        if (points64 == 0u || bytes64 > (std::numeric_limits<UINT>::max)())
        {
            SetFatalExperimentFailure(1525u, L"Invalid Guide snapshot workload.");
            return;
        }
        const UINT bytes = static_cast<UINT>(bytes64);
        if (!runtime->trajectoryStaging)
        {
            D3D11_BUFFER_DESC desc = {};
            desc.ByteWidth = bytes;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(m_device->CreateBuffer(&desc, nullptr, &runtime->trajectoryStaging)))
            {
                SetFatalExperimentFailure(1526u, L"Guide snapshot staging creation failed.");
                return;
            }
        }
        const std::filesystem::path dir = GetEnvironmentVariableString(L"HAIRGPU_N01_TELEMETRY_DIR");
        const auto path = dir / L"guide_trajectory.bin";
        if (dir.empty() || (!runtime->trajectoryStarted && std::filesystem::exists(path)))
        {
            SetFatalExperimentFailure(1527u, L"Guide trajectory requires a fresh evidence directory.");
            return;
        }
        std::ofstream out(path, std::ios::binary | std::ios::app);
        const uint32_t header[5] = {0x47545231u, m_globalFrameIndex,
            static_cast<uint32_t>(points64), m_asset.particlesPerStrand, m_asset.guideStrandCount};
        out.write(reinterpret_cast<const char*>(header), sizeof(header));
        const auto capture = [&](ID3D11Buffer* source) -> bool
        {
            if (!source || !out) return false;
            D3D11_BUFFER_DESC sourceDesc = {};
            source->GetDesc(&sourceDesc);
            if (sourceDesc.ByteWidth < bytes) return false;
            D3D11_BOX box = {};
            box.right = bytes;
            box.bottom = 1u;
            box.back = 1u;
            N01UnbindCompute(m_context.Get());
            m_context->CopySubresourceRegion(runtime->trajectoryStaging.Get(), 0u, 0u, 0u, 0u, source, 0u, &box);
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (FAILED(m_context->Map(runtime->trajectoryStaging.Get(), 0u, D3D11_MAP_READ, 0u, &mapped))) return false;
            const bool valid = mapped.pData != nullptr;
            if (valid) out.write(static_cast<const char*>(mapped.pData), bytes);
            m_context->Unmap(runtime->trajectoryStaging.Get(), 0u);
            return valid && static_cast<bool>(out);
        };
        if (!capture(m_positions[m_currentBufferIndex].buffer.Get()) ||
            !capture(m_previousPositions[m_currentBufferIndex].buffer.Get()))
        {
            SetFatalExperimentFailure(1528u, L"Guide trajectory capture failed.");
            return;
        }
        out.flush();
        if (!out)
        {
            SetFatalExperimentFailure(1529u, L"Guide trajectory output failed.");
            return;
        }
        // The group flags are the final classification/compaction input,
        // not the post-watchdog state. Capture only for a real partial frame.
        // Full-dynamic samples have no valid per-group reuse classification.
        const auto auditPath = dir / L"certificate_classification.bin";
        if (!runtime->trajectoryStarted && std::filesystem::exists(auditPath))
        {
            SetFatalExperimentFailure(1527u, L"Certificate audit requires a fresh directory.");
            return;
        }
        const uint32_t groups = runtime->groupCount;
        const uint32_t partial = runtime->lastFrameUsedFullDynamic ? 0u : 1u;
        const uint32_t auditHeader[4] = {0x43455231u, m_globalFrameIndex, groups, partial};
        std::ofstream audit(auditPath, std::ios::binary | std::ios::app);
        audit.write(reinterpret_cast<const char*>(auditHeader), sizeof(auditHeader));
        if (partial != 0u)
        {
            D3D11_BUFFER_DESC sourceDesc = {};
            runtime->flags.buffer->GetDesc(&sourceDesc);
            if (groups == 0u || static_cast<uint64_t>(groups)*16u != sourceDesc.ByteWidth)
            {
                SetFatalExperimentFailure(1525u, L"Invalid certificate classification layout.");
                return;
            }
            if (!runtime->certificateAuditStaging)
            {
                D3D11_BUFFER_DESC desc = {};
                desc.ByteWidth = sourceDesc.ByteWidth;
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                if (FAILED(m_device->CreateBuffer(&desc, nullptr, &runtime->certificateAuditStaging)))
                {
                    SetFatalExperimentFailure(1526u, L"Certificate audit staging creation failed.");
                    return;
                }
            }
            N01UnbindCompute(m_context.Get());
            m_context->CopyResource(runtime->certificateAuditStaging.Get(), runtime->flags.buffer.Get());
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (FAILED(m_context->Map(runtime->certificateAuditStaging.Get(), 0u, D3D11_MAP_READ, 0u, &mapped)))
            {
                SetFatalExperimentFailure(1528u, L"Certificate classification readback failed.");
                return;
            }
            if (mapped.pData)
                audit.write(static_cast<const char*>(mapped.pData), sourceDesc.ByteWidth);
            else
                audit.setstate(std::ios::failbit);
            m_context->Unmap(runtime->certificateAuditStaging.Get(), 0u);
        }
        audit.flush();
        if (!audit)
        {
            SetFatalExperimentFailure(1529u, L"Certificate classification output failed.");
            return;
        }
        runtime->trajectoryStarted = true;
        if (!runtime->captureFollowerTrajectory) return;

        // Deterministic stratified sample of actual follower strands, all points
        // and both time levels, in a distinct quality-only evidence stream.
        const uint32_t followers = m_asset.followerStrandCount;
        const uint32_t sampleCount = std::min<uint32_t>(128u, followers);
        const uint32_t particles = m_asset.particlesPerStrand;
        if (sampleCount == 0u || particles == 0u)
        {
            SetFatalExperimentFailure(1531u, L"Follower trajectory requires followers.");
            return;
        }
        const UINT strandBytes = particles * sizeof(GpuParticle);
        const UINT sampleBytes = sampleCount * strandBytes;
        if (!runtime->followerTrajectoryStaging)
        {
            D3D11_BUFFER_DESC desc = {};
            desc.ByteWidth = sampleBytes;
            desc.Usage = D3D11_USAGE_STAGING;
            desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            if (FAILED(m_device->CreateBuffer(&desc, nullptr, &runtime->followerTrajectoryStaging)))
            {
                SetFatalExperimentFailure(1532u, L"Follower trajectory staging creation failed.");
                return;
            }
        }
        const auto followerPath = dir / L"follower_trajectory.bin";
        if (!runtime->followerTrajectoryStarted && std::filesystem::exists(followerPath))
        {
            SetFatalExperimentFailure(1533u, L"Follower trajectory output already exists.");
            return;
        }
        std::ofstream followerOut(followerPath, std::ios::binary | std::ios::app);
        const uint32_t followerHeader[5] = {0x47545231u, m_globalFrameIndex,
            sampleCount * particles, particles, sampleCount};
        followerOut.write(reinterpret_cast<const char*>(followerHeader), sizeof(followerHeader));
        const auto captureFollowers = [&](ID3D11Buffer* source) -> bool
        {
            if (!source || !followerOut) return false;
            D3D11_BUFFER_DESC desc = {};
            source->GetDesc(&desc);
            N01UnbindCompute(m_context.Get());
            for (uint32_t i = 0u; i < sampleCount; ++i)
            {
                const uint64_t follower = static_cast<uint64_t>(i) * followers / sampleCount;
                const uint64_t start = (static_cast<uint64_t>(m_asset.guideStrandCount) + follower) * strandBytes;
                if (start + strandBytes > desc.ByteWidth) return false;
                D3D11_BOX box = {};
                box.left = static_cast<UINT>(start);
                box.right = box.left + strandBytes;
                box.bottom = 1u;
                box.back = 1u;
                m_context->CopySubresourceRegion(runtime->followerTrajectoryStaging.Get(), 0u,
                    i * strandBytes, 0u, 0u, source, 0u, &box);
            }
            D3D11_MAPPED_SUBRESOURCE mapped = {};
            if (FAILED(m_context->Map(runtime->followerTrajectoryStaging.Get(), 0u, D3D11_MAP_READ, 0u, &mapped))) return false;
            const bool valid = mapped.pData != nullptr;
            if (valid) followerOut.write(static_cast<const char*>(mapped.pData), sampleBytes);
            m_context->Unmap(runtime->followerTrajectoryStaging.Get(), 0u);
            return valid && static_cast<bool>(followerOut);
        };
        if (!captureFollowers(m_positions[m_currentBufferIndex].buffer.Get()) ||
            !captureFollowers(m_previousPositions[m_currentBufferIndex].buffer.Get()))
        {
            SetFatalExperimentFailure(1534u, L"Follower trajectory capture failed.");
            return;
        }
        followerOut.flush();
        if (!followerOut)
        {
            SetFatalExperimentFailure(1535u, L"Follower trajectory output failed.");
            return;
        }
        runtime->followerTrajectoryStarted = true;
    }

    void GpuHairViewer::WriteNovelty01FormalTelemetry()
    {
        const N01RuntimePointer runtimePointer = N01FindRuntime(this);
        if (!runtimePointer || !runtimePointer->formalTelemetryEnabled)
        {
            return;
        }
        Novelty01RuntimeState& runtime = *runtimePointer;

        if (runtime.formalTelemetryDirectory.empty())
        {
            runtime.formalTelemetryDirectory =
                GetEnvironmentVariableString(L"HAIRGPU_N01_TELEMETRY_DIR");
            if (runtime.formalTelemetryDirectory.empty())
            {
                runtime.formalTelemetryDirectory =
                    GetEnvironmentVariableString(L"HAIRGPU_TELEMETRY_DIR");
            }
            if (runtime.formalTelemetryDirectory.empty())
            {
                runtime.formalTelemetryDirectory =
                    std::filesystem::current_path() / L"novelty01_telemetry";
            }
            runtime.formalTelemetryRunName =
                GetEnvironmentVariableString(L"HAIRGPU_TELEMETRY_RUN_NAME");
            if (runtime.formalTelemetryRunName.empty())
            {
                runtime.formalTelemetryRunName = L"novelty01";
            }
        }

        Novelty01RuntimeState::FormalTelemetryRow row = {};
        row.frame = m_globalFrameIndex;
        row.sourceFrame = runtime.latestCounterSourceFrame;
        row.variant = static_cast<uint32_t>(runtime.variant);
        row.featureMask = runtime.featureMask;
        row.proposalMillisecondsEwma = runtime.proposalMillisecondsEwma;
        row.fullDynamicMillisecondsEwma = runtime.fullDynamicMillisecondsEwma;
        row.usedFullDynamic = runtime.lastFrameUsedFullDynamic ? 1u : 0u;
        row.fullDynamicDecisionReasons = runtime.fullDynamicDecisionReasons;
        row.decisionCounterSourceFrame = runtime.fullDynamicDecisionCounterSourceFrame;
        row.decisionCounterValid = runtime.fullDynamicDecisionCounterValid;
        const size_t counterRouteSlot = row.sourceFrame % runtime.fullDynamicBySourceFrame.size();
        row.countersValid = runtime.latestCountersValid && runtime.routeSourceValid[counterRouteSlot] &&
            runtime.routeSourceTags[counterRouteSlot] == row.sourceFrame &&
            runtime.fullDynamicBySourceFrame[counterRouteSlot] == 0u;
        row.preSolveCountsValid = runtime.preSolveCountsValid;
        row.preSolveDynamicCount = runtime.preSolveDynamicCount;
        row.preSolveRepairCount = runtime.preSolveRepairCount;
        row.baselineRebaseCount = runtime.baselineRebaseCount;
        row.capacityGuardMs = runtime.capacityGuardMs;
        row.groupCount = runtime.groupCount;
        row.blockCount = runtime.blockCount;
        row.payloadCapacity = runtime.payloadCapacity;
        row.groupsPerBlock = runtime.groupsPerBlock;
        row.initializationCount = runtime.runtimeInitializationCount;
        row.runtimeFlags = runtime.constants.runtimeFlags;
        row.dynamicRatioThreshold = runtime.dynamicRatioThreshold;
        row.gpuOnlyTiming = runtime.gpuOnlyTimingPolicy;
        row.recoveryProbeRemaining = runtime.recoveryProbeRemaining;
        row.faultKind = runtime.faultKind;
        row.sameFollowerReference = runtime.sameFollowerReference;
        row.forcedDynamicFloorPercent = runtime.forcedDynamicFloorPercent;
        row.faultSubmittedFrame = runtime.faultSubmittedFrame;
        row.compactFollowerPoints = runtime.compactFollowerPoints && runtime.indirectDispatchReady &&
            (runtime.featureMask & hairgpu::novelty01::Feature_IndirectDispatch) != 0u;
        row.followerReferenceSamples = runtime.groundTruthFollowerSamples;
        row.invalidFollowerReferenceSamples = runtime.groundTruthInvalidFollowerSamples;
        row.counters = runtime.latestCounters.values;
        row.groundTruthSamples = runtime.formalAggregate.sampleCount;
        row.groundTruthStaticSamples = runtime.groundTruthStaticSamples;
        row.groundTruthInvalidSamples = runtime.groundTruthInvalidSamples;
        row.referenceIssuedFrames = runtime.referenceIssuedFrames;
        row.referenceResolvedFrames = runtime.referenceResolvedFrames;
        row.falseStaticSamples = runtime.formalAggregate.falseStaticCount;
        row.falseDynamicSamples = runtime.latestCounters.Get(
            hairgpu::novelty01::Counter_FalseDynamic);
        row.positionRmseMm = runtime.formalAggregate.PositionRmseMm();
        row.positionMaxMm = runtime.formalAggregate.maximumPositionErrorMm;
        row.followerErrorMm = runtime.formalAggregate.followerPositionErrorMm;
        row.renderErrorMm = runtime.formalAggregate.renderGeometryErrorMm;
        runtime.formalTelemetryRows.push_back(row);
    }
