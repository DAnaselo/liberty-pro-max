#include "ff_postfx_shaders.h"

#include <cstdio>
#include <string>

#include "runtime/hlsl/hlsl.h"

namespace {

int g_failures = 0;

void CheckCompile(const char* name, const char* src, const char* entry, const char* profile) {
  recomp::hlsl::Program prog;
  std::string err;
  if (!recomp::hlsl::Compile(src, {}, entry, profile, 0, &prog, &err)) {
    std::fprintf(stderr, "ff_postfx_shaders_test: %s (%s/%s) FAILED: %s\n", name, entry, profile, err.c_str());
    ++g_failures;
  }
}

}  // namespace

int main() {
  using namespace recomp::gen::ff_postfx_shader;
  CheckCompile("kPostFxVS", kPostFxVS, "main", "vs_3_0");
  CheckCompile("kBlitPS", kBlitPS, "main", "ps_3_0");
  CheckCompile("kStippleFilterPS", kStippleFilterPS, "main", "ps_3_0");
  CheckCompile("kDofBlurPS", kDofBlurPS, "main", "ps_3_0");
  CheckCompile("kDofTentPS", kDofTentPS, "main", "ps_3_0");
  CheckCompile("kDofCocPS", kDofCocPS, "main", "ps_3_0");
  CheckCompile("SSPrepass", kSunShaftsPS, "SSPrepass", "ps_3_0");
  CheckCompile("SSDraw", kSunShaftsPS, "SSDraw", "ps_3_0");
  CheckCompile("SSAdd", kSunShaftsPS, "SSAdd", "ps_3_0");
  if (g_failures == 0) std::printf("ff_postfx_shaders_test: ok (9/9 shaders)\n");
  return g_failures ? 1 : 0;
}
