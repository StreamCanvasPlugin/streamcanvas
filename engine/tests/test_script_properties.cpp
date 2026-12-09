// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Diego Lopes <diego95lopes@gmail.com>
//
// Headless console test for script properties: declarations, value checks,
// live updates, buttons and invalid declarations.

#include "script.h"
#include "script_test_util.h"

#include <string>
#include <utility>
#include <vector>

using script_test_util::Check;
using script_test_util::g_failures;
using script_test_util::PollUntil;
using script_test_util::WriteScript;
using nlohmann::json;

namespace {

// _get_data returns every value as one string. A long poll interval means a
// new result can only come from the fetch that follows a change or a click.
const char* kScript = R"LUA(
_poll_interval = 60
assert(properties == nil)
local clicks, changes = 0, 0
_properties = {
  { name = "minutes", type = "number", label = "Duration", default = 5, min = 0, max = 99, suffix = " min" },
  { name = "speed", type = "slider", min = 0, max = 1, step = 0.1, default = 0.5 },
  { name = "start", type = "string", default = "10:00", mask = "99:99" },
  { name = "logo", type = "file", filter = "Images (*.png)" },
  { name = "loop", type = "boolean" },
  { name = "side", type = "choice", options = { "home", "away" } },
  { name = "reset", type = "button", on_click = function() clicks = clicks + 1 end },
  { name = "broken", type = "button", on_click = function() error("expected by the test") end },
}
function _on_properties_changed() changes = changes + 1 end
function _get_data()
  local p = properties
  return { { v = table.concat({ tostring(p.minutes), tostring(p.speed), p.start, p.logo,
                                tostring(p.loop), p.side }, "|"),
             clicks = tostring(clicks), changes = changes > 0 and "yes" or "no" } }
end
)LUA";

std::string Field(const ScriptDataSource& ds, const std::string& key)
{
    const auto records = ds.GetData();
    if (records.empty()) return {};
    for (const auto& [k, v] : records[0])
        if (k == key) return v;
    return {};
}

bool WaitFor(const ScriptDataSource& ds, const std::string& key, const std::string& want)
{
    const bool ok = PollUntil([&] { return Field(ds, key) == want; });
    if (!ok) std::fprintf(stderr, "  %s is '%s', expected '%s'\n", key.c_str(), Field(ds, key).c_str(), want.c_str());
    return ok;
}

void TestValues()
{
    const std::string path = WriteScript("properties", kScript);

    ScriptDataSource ds(path);
    Check(WaitFor(ds, "v", "5|0.5|10:00||false|home"), "defaults reach the first fetch");
    Check(Field(ds, "changes") == "yes", "_on_properties_changed runs after load");

    const auto props = ds.Properties();
    Check(props.size() == 8, "every declaration is published");
    if (props.size() != 8) return;
    Check(props[0].label == "Duration" && props[0].suffix == " min" && props[0].decimals == 0, "number fields");
    Check(props[1].decimals == 2 && props[1].label == "speed", "a fractional step gives decimals; label defaults to name");
    Check(props[2].mask == "99:99" && props[3].filter == "Images (*.png)", "string and file fields");
    Check(props[5].options == std::vector<std::string>({"home", "away"}), "choice options");

    ds.SetPropertyValues({{"minutes", 12}, {"speed", 0.25}, {"start", "08:30"}, {"logo", "/a.png"},
                          {"loop", true}, {"side", "away"}});
    Check(WaitFor(ds, "v", "12|0.25|08:30|/a.png|true|away"), "new values are fetched immediately");

    const json bad = {{"minutes", 500}, {"speed", "fast"}, {"start", 3}, {"loop", "yes"},
                      {"side", "north"}, {"unknown", 1}};
    ds.SetPropertyValues(bad);
    Check(WaitFor(ds, "v", "99|0.5|10:00||false|home"), "numbers are clamped and wrong types use the default");
    Check(ds.PropertyValues() == bad, "saved values are kept unchanged, including unknown names");

    ds.PressButton("reset");
    Check(WaitFor(ds, "clicks", "1"), "a button runs on_click and fetches");
    ds.PressButton("broken");
    ds.PressButton("missing");
    ds.PressButton("reset");
    Check(WaitFor(ds, "clicks", "2"), "a failing or unknown button does not stop the script");

    ScriptDataSource saved(path, {{"minutes", 7}});
    Check(WaitFor(saved, "v", "7|0.5|10:00||false|home"), "saved values reach the first fetch");
}

void TestInvalid()
{
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"{ type = 'number' }", "missing 'name'"},
        {"{ name = 'a', type = 'boolean' }, { name = 'a', type = 'boolean' }", "duplicate name"},
        {"{ name = 'a', type = 'color' }", "unknown type"},
        {"{ name = 'a', type = 'number', min = 5, max = 5 }", "'max' must be greater"},
        {"{ name = 'a', type = 'slider', step = 0 }", "'step' must be greater"},
        {"{ name = 'a', type = 'slider', max = 10, step = 0.000001 }", "at most 1000000 steps"},
        {"{ name = 'a', type = 'choice', options = {} }", "must not be empty"},
        {"{ name = 'a', type = 'button' }", "on_click"},
    };
    for (const auto& [decl, message] : cases) {
        const json values = {{"a", 1}};
        ScriptDataSource ds(WriteScript("properties_bad", "_properties = { " + decl + " }"), values);
        PollUntil([&] { return ds.LoadFailed(); });
        const std::string error = ds.GetLoadError();
        Check(ds.LoadFailed() && error.find(message) != std::string::npos &&
                  error.find("_properties[") != std::string::npos,
              ("invalid: " + message).c_str());
        Check(ds.PropertyValues() == values, "invalid: saved values are kept");
    }
}

}  // namespace

int main()
{
    TestValues();
    TestInvalid();

    if (g_failures == 0) {
        std::printf("\nAll checks passed.\n");
        return 0;
    }
    std::fprintf(stderr, "\n%d check(s) FAILED.\n", g_failures);
    return 1;
}
