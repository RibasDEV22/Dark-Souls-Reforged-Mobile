        // redundant full-screen pass, this keeps the launcher switches from
        // creating AO/DOF in scenes where the game explicitly removes them.
        if ((nf.valid & 1u) && (nf.ao_radius <= 0.0f || nf.ao_power <= 0.0f))
            active &= ~uint32_t(dsr::enhanced_rendering::AmbientOcclusion);
        // A valid native DOF tuple with zero far/near strength must not disable
        // the replacement: signedCircleOfConfusion() deliberately keeps native
        // far strength at zero while supplying its bounded near-focus fallback.
        // The game's enable bit above remains authoritative for area-level off.

        // Keep preflight readiness when the game intentionally disables both effects.
        // No GPU pass is needed; the next enabled area can resume without rearming.
        if (!active) {
            enhanced_depth_ready_ = requested;
            if (render_trace_.Active()) render_trace_.Event("enhanced_depth native_disabled state=" + std::to_string(native_state), true);
            return nullptr;
        }
        // Fixed background focus plane, moved behind the playable near/mid scene.
        // Smaller reciprocal depth means farther from the camera.
        constexpr float q = 0.004f;
        uint32_t half_push[19]={active,FloatBits(1.0f/w),FloatBits(1.0f/h),FloatBits(1.0f/src.width),FloatBits(1.0f/src.height),FloatBits(q),nf.valid,
            FloatBits(nf.clip_near),FloatBits(nf.clip_far),FloatBits(nf.far_begin),FloatBits(nf.far_end),FloatBits(nf.far_strength),