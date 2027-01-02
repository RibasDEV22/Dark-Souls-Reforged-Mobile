#include "hle/nvn/shader/translator.h"
#include <cassert>
#include <cstring>
#include <vector>

using namespace dsr::hle::nvn::shader;

// Synthetic NVN fragment header + unconditional EXIT only. No guest shader
// or game asset is bundled. Check that hybrid transport preserves the original
// output ABI, adds exactly one free varying/atlas, and rejects unsafe exports.
int main(){
    std::vector<uint8_t> code(0x90,0);
    uint32_t sph=5u<<10,mask=0xfu;
    const uint64_t exit=0xe300000000070000ull;
    std::memcpy(code.data()+0x30,&sph,4);
    std::memcpy(code.data()+0x30+18*4,&mask,4);
    std::memcpy(code.data()+0x88,&exit,8);
    TranslateOptions o;
    const auto native=Translate(code.data(),code.size(),o);
    assert(native.ok&&native.info.output_mask==1&&!native.info.reforged_water_applied);
    o.vesper_material_input=4;
    o.vesper_material_sampler=7;
    auto hybrid=Translate(code.data(),code.size(),o);
    assert(hybrid.ok&&hybrid.info.vesper_native_material_applied&&hybrid.info.reforged_water_applied);
    assert(hybrid.info.input_mask==(1u<<3)&&hybrid.info.texture_mask==(1u<<6));
    assert(hybrid.info.output_mask==native.info.output_mask&&hybrid.info.cbuf_mask==native.info.cbuf_mask);
    assert(!hybrid.info.writes_depth&&!hybrid.info.uses_discard);
    o.depth_test_func=4;
    auto sw=Translate(code.data(),code.size(),o);
    assert(sw.ok&&sw.info.vesper_native_material_applied&&sw.info.uses_discard);
    assert(sw.info.texture_mask==((1u<<6)|(1u<<31)));
    o.depth_test_func=0;o.alpha_func=4;
    auto alpha=Translate(code.data(),code.size(),o);
    assert(alpha.ok&&!alpha.info.vesper_native_material_applied);
    o.alpha_func=8;mask=7u;
    std::memcpy(code.data()+0x30+18*4,&mask,4);
    auto rgb=Translate(code.data(),code.size(),o);
    assert(rgb.ok&&!rgb.info.vesper_native_material_applied);
}
