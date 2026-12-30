// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// IronCaps' rules on made-up machines, and the real machine's report (any machine: it must only be consistent).
#include <cstdio>

#include "coregs/caps.h"

using namespace coregs::caps;

static int failures = 0;
static void check(bool ok, const char *what) {
  if (ok) return;
  ++failures;
  std::printf("FAIL: %s\n", what);
}
static Adapter card(const char *name, const char *missing = "", bool software = false) {
  Adapter a;
  a.name = name;
  a.missing = missing;
  a.software = software;
  return a;
}
static Report api(Api which, std::vector<Adapter> cards, const char *problem = "", bool built = true) {
  Report r;
  r.api = which;
  r.built = built;
  r.problem = problem;
  r.adapters = std::move(cards);
  return r;
}

int main() {
  const std::vector<Report> good = {api(Api::vulkan, {card("A"), card("B")}), api(Api::d3d12, {card("A")}), api(Api::d3d11, {card("A")})};
  for (const char *wanted : {"", "auto"}) {
    const Choice c = choose(good, wanted);
    check(c.ok && c.automatic && c.api == Api::vulkan && c.adapter == "A" && c.explanation.empty(), "Vulkan first when compatible");
  }
  check(choose(good, "", "B").adapter == "B", "the card asked for");
  for (const char *wanted : {"vulkan", "d3d12", "d3d11"}) {
    const Choice c = choose(good, wanted);
    check(c.ok && !c.automatic && std::string(name(c.api)) == wanted, "the API asked for");
  }
  const std::vector<Report> old = {api(Api::vulkan, {}, "Vulkan is not installed"), api(Api::d3d12, {card("A", "enhanced barriers")}), api(Api::d3d11, {card("A")})};
  Choice c = choose(old, "auto");
  check(c.ok && c.api == Api::d3d11 && c.explanation.find("Vulkan is not installed") != std::string::npos &&
            c.explanation.find("enhanced barriers") != std::string::npos, "automatic: the next API, and it says why");
  c = choose(old, "d3d12");
  check(!c.ok && c.explanation.find("d3d12") != std::string::npos && c.explanation.find("enhanced barriers") != std::string::npos,
        "by name and incompatible: refused with the reason, never replaced");
  check(!choose(old, "vulkan").ok, "by name and not installed: refused");
  check(!choose(good, "opengl").ok && !choose(good, "Vulkan ").ok, "not an API");
  const std::vector<Report> cpu = {api(Api::vulkan, {card("lavapipe", "", true)}), api(Api::d3d12, {card("A")}), api(Api::d3d11, {}, "", false)};
  check(choose(cpu, "").api == Api::d3d12, "a card before the CPU");
  check(choose(cpu, "vulkan").ok, "the CPU when asked for");
  check(!choose(cpu, "d3d11").ok, "a backend this build lacks");
  check(choose({cpu[0]}, "").ok, "the CPU when there is nothing else");
  check(!choose({}, "").ok, "nothing at all");

  const std::vector<Report> here = probe_all();
  check(here.size() == 3, "three reports");
  for (const Report &r : here) {
    check(r.best() != nullptr || !r.refusal().empty(), "a reason for every refusal");
    for (const Adapter &a : r.adapters) check(!a.name.empty() && a.vendor_id != 0 && (!a.compatible() || a.max_image >= 4096), "a whole description");
  }
  const std::string text = json(here);
  check(text.find("\"irongs_caps\": 2") != std::string::npos, "json");
  std::printf("%sironcaps: %d failures\n", text.c_str(), failures);
  return failures != 0;
}
