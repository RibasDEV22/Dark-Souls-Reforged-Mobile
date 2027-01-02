#pragma once
#include "hle/nvn/enhanced_temporal/flow_policy.h"
namespace dsr::hle::nvn::efg {
using temporal::kMotionRange;
using temporal::kMotionBias;
using temporal::kMotionScale;
using temporal::kLegacyBias;
using temporal::kLegacyScale;
using temporal::EncodeMotion;
using temporal::DecodeMotion;
using temporal::CeilDiv;
using temporal::FlowExtent;
using temporal::FlowGeometry;
}
