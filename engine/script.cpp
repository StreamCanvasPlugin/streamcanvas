// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Diego Lopes <diego95lopes@gmail.com>

#include "script.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <optional>
#include <set>

#include "lua_http.h"
#include "lua_json.h"
#include "lua_xml.h"

namespace {
// Bounds how long GetDataBlocking() waits for a whole _get_data() run to
// complete. Deliberately separate from lua_http::kRequestTimeout, which caps
// a single HTTP call: a _get_data() that issues several sequential http.*
// calls (each individually within its own budget) can legitimately take
// longer than any one of them.
constexpr std::chrono::seconds kInstantFetchTimeout{30};

// Resolves whatever Lua passed to trigger_out(...) into a Title uuid:
//  - nil / no argument  -> "" (the "every title reading this source" sentinel)
//  - a `{id=, name=}` handle from scene.find_titles/scene.titles -> its id
//  - a raw uuid string  -> itself
// Anything else (or a table with no string `id`) yields no value, so the
// caller can complain instead of silently hiding every title on the source.
std::optional<std::string> TitleIdFromLua(const sol::object& title)
{
    switch (title.get_type()) {
        case sol::type::none:
        case sol::type::lua_nil:
            return std::string();
        case sol::type::string:
            return title.as<std::string>();
        case sol::type::table: {
            sol::optional<std::string> id = title.as<sol::table>()["id"];
            if (id) return *id;
            return std::nullopt;
        }
        default:
            return std::nullopt;
    }
}

// ── _properties parsing ─────────────────────────────────────────────────
// Every error is a sol::error naming the entry, so the load-failure catch in
// WorkerMain reports it. Fields are type-checked before they are read.
using Type = ScriptProperty::Type;

[[noreturn]] void Fail(const std::string& where, const std::string& msg)
{
    throw sol::error(where + ": " + msg);
}

bool IsIntegral(double x)
{
    return x == std::floor(x);
}

std::optional<std::string> ReadString(const sol::table& t, const char* key, const std::string& where)
{
    sol::object o = t[key];
    if (o.get_type() == sol::type::lua_nil) return std::nullopt;
    if (o.get_type() != sol::type::string) Fail(where, std::string("'") + key + "' must be a string");
    return o.as<std::string>();
}

std::optional<double> ReadNumber(const sol::table& t, const char* key, const std::string& where)
{
    sol::object o = t[key];
    if (o.get_type() == sol::type::lua_nil) return std::nullopt;
    if (o.get_type() != sol::type::number) Fail(where, std::string("'") + key + "' must be a number");
    double d = o.as<double>();
    if (!std::isfinite(d)) Fail(where, std::string("'") + key + "' must be a finite number");
    return d;
}

std::optional<bool> ReadBool(const sol::table& t, const char* key, const std::string& where)
{
    sol::object o = t[key];
    if (o.get_type() == sol::type::lua_nil) return std::nullopt;
    if (o.get_type() != sol::type::boolean) Fail(where, std::string("'") + key + "' must be a boolean");
    return o.as<bool>();
}

nlohmann::json NumberJson(double d, int decimals)
{
    return decimals == 0 ? nlohmann::json(static_cast<int64_t>(std::llround(d))) : nlohmann::json(d);
}

// Parses entry `index` (1-based). `onClick` receives a button's function.
ScriptProperty ParseProperty(const sol::object& entry, int index, const std::set<std::string>& seen,
                             sol::protected_function& onClick)
{
    std::string where = "_properties[" + std::to_string(index) + "]";
    if (entry.get_type() != sol::type::table) Fail(where, "must be a table");
    sol::table t = entry.as<sol::table>();

    ScriptProperty p;
    auto name = ReadString(t, "name", where);
    if (!name || name->empty()) Fail(where, "missing 'name'");
    p.name = *name;
    where += " ('" + p.name + "')";
    if (seen.count(p.name)) Fail(where, "duplicate name");

    auto type = ReadString(t, "type", where);
    if (!type) Fail(where, "missing 'type'");
    if (*type == "string") p.type = Type::String;
    else if (*type == "number") p.type = Type::Number;
    else if (*type == "slider") p.type = Type::Slider;
    else if (*type == "boolean") p.type = Type::Boolean;
    else if (*type == "file") p.type = Type::File;
    else if (*type == "choice") p.type = Type::Choice;
    else if (*type == "button") p.type = Type::Button;
    else Fail(where, "unknown type '" + *type + "'");

    p.label = ReadString(t, "label", where).value_or(p.name);
    p.tooltip = ReadString(t, "tooltip", where).value_or("");

    switch (p.type) {
        case Type::String:
            p.defaultValue = ReadString(t, "default", where).value_or("");
            p.pattern = ReadString(t, "pattern", where).value_or("");
            p.mask = ReadString(t, "mask", where).value_or("");
            p.placeholder = ReadString(t, "placeholder", where).value_or("");
            break;
        case Type::File:
            p.defaultValue = ReadString(t, "default", where).value_or("");
            p.filter = ReadString(t, "filter", where).value_or("");
            break;
        case Type::Boolean:
            p.defaultValue = ReadBool(t, "default", where).value_or(false);
            break;
        case Type::Number:
        case Type::Slider: {
            bool slider = p.type == Type::Slider;
            auto min = ReadNumber(t, "min", where);
            auto max = ReadNumber(t, "max", where);
            auto step = ReadNumber(t, "step", where);
            auto def = ReadNumber(t, "default", where);
            auto decimals = ReadNumber(t, "decimals", where);
            p.min = min.value_or(slider ? 0.0 : -1e9);
            p.max = max.value_or(slider ? 100.0 : 1e9);
            p.step = step.value_or(1.0);
            if (p.max <= p.min) Fail(where, "'max' must be greater than 'min'");
            if (p.step <= 0) Fail(where, "'step' must be greater than 0");
            if (slider && (p.max - p.min) / p.step > 1e6) Fail(where, "a slider can have at most 1000000 steps");
            double d = std::clamp(def.value_or(0.0), p.min, p.max);
            if (decimals) {
                if (!IsIntegral(*decimals) || *decimals < 0 || *decimals > 9)
                    Fail(where, "'decimals' must be an integer from 0 to 9");
                p.decimals = static_cast<int>(*decimals);
            } else {
                bool whole = IsIntegral(p.step) && IsIntegral(d) && IsIntegral(p.min) && IsIntegral(p.max);
                p.decimals = whole ? 0 : 2;
            }
            p.defaultValue = NumberJson(d, p.decimals);
            p.prefix = ReadString(t, "prefix", where).value_or("");
            p.suffix = ReadString(t, "suffix", where).value_or("");
            break;
        }
        case Type::Choice: {
            sol::object o = t["options"];
            if (o.get_type() != sol::type::table) Fail(where, "'options' must be a list of strings");
            sol::table opts = o.as<sol::table>();
            for (size_t i = 1, n = opts.size(); i <= n; ++i) {
                sol::object v = opts[i];
                if (v.get_type() != sol::type::string) Fail(where, "'options' must be a list of strings");
                p.options.push_back(v.as<std::string>());
            }
            if (p.options.empty()) Fail(where, "'options' must not be empty");
            auto def = ReadString(t, "default", where);
            if (def && std::find(p.options.begin(), p.options.end(), *def) == p.options.end())
                Fail(where, "'default' is not one of the options");
            p.defaultValue = def.value_or(p.options.front());
            break;
        }
        case Type::Button: {
            sol::object f = t["on_click"];
            if (f.get_type() != sol::type::function) Fail(where, "a button needs a function 'on_click'");
            onClick = t["on_click"].get<sol::protected_function>();
            break;
        }
    }
    return p;
}

// The value Lua sees for `p`: the saved value when it has the right type,
// else the default. Numbers are clamped.
nlohmann::json CoerceValue(const ScriptProperty& p, const nlohmann::json* v)
{
    if (!v) return p.defaultValue;
    switch (p.type) {
        case Type::String:
        case Type::File:
            return v->is_string() ? *v : p.defaultValue;
        case Type::Boolean:
            return v->is_boolean() ? *v : p.defaultValue;
        case Type::Choice:
            return v->is_string() && std::find(p.options.begin(), p.options.end(), v->get<std::string>()) != p.options.end()
                ? *v : p.defaultValue;
        case Type::Number:
        case Type::Slider: {
            if (!v->is_number()) return p.defaultValue;
            double d = v->get<double>();
            if (!std::isfinite(d)) return p.defaultValue;
            return NumberJson(std::clamp(d, p.min, p.max), p.decimals);
        }
        default:
            return nullptr;
    }
}
}  // namespace

ScriptDataSource::ScriptDataSource(const std::string& path, nlohmann::json values)
    : scriptFilePath(path)
    , m_values(values.is_object() ? std::move(values) : nlohmann::json::object())
{
    m_worker = std::thread(&ScriptDataSource::WorkerMain, this);
}

ScriptDataSource::~ScriptDataSource()
{
    m_stopRequested.store(true, std::memory_order_release);
    m_jobCv.notify_all();
    if (m_worker.joinable())
        m_worker.join();
}

void ScriptDataSource::WorkerMain()
{
    try {
        L.open_libraries(
            sol::lib::base,
            sol::lib::bit32,
            sol::lib::coroutine,
            sol::lib::io,
            sol::lib::math,
            sol::lib::os,
            sol::lib::package,
            sol::lib::string,
            sol::lib::table,
            sol::lib::utf8
        );
        lua_http::Register(L);
        lua_json::Register(L);
        lua_xml::Register(L);
        L.safe_script_file(scriptFilePath);

        m_getData = L["_get_data"];
        m_onTriggerIn = L["_on_trigger_in"];
        m_onTriggerOut = L["_on_trigger_out"];

        // Registered after safe_script_file, so these are callable from
        // _get_data/_on_trigger_* but not at script load time.
        L.set_function("trigger_out", [this](sol::object title) {
            if (auto id = TitleIdFromLua(title)) {
                TriggerOut(*id);
                return;
            }
            std::cerr << "trigger_out: expected a title handle (from scene.find_titles), "
                         "a title id string, or no argument" << std::endl;
        });

        sol::table sceneTable = L.create_table();
        sceneTable.set_function("titles", [this]() {
            sol::table out = L.create_table();
            for (const TitleRef& t : TitleDirectory())
                out.add(MakeTitleHandle(t));
            return out;
        });
        sceneTable.set_function("find_titles", [this](const std::string& name) {
            sol::table out = L.create_table();
            for (const TitleRef& t : TitleDirectory())
                if (t.name == name) out.add(MakeTitleHandle(t));
            return out;
        });
        L["scene"] = sceneTable;

        m_onPropertiesChanged = L["_on_properties_changed"];
        ParseProperties();

        sol::optional<double> interval = L["_poll_interval"];
        m_pollInterval = interval.value_or(0.25);
    } catch (const sol::error& e) {
        std::cerr << "ScriptDataSource: failed to load '" << scriptFilePath << "': " << e.what() << std::endl;
        {
            std::lock_guard<std::mutex> lock(m_loadErrorMutex);
            m_loadError = e.what();
        }
        m_loadFailed.store(true, std::memory_order_release);
        return;  // worker exits; destructor's join() still works, data stays empty forever
    }

    ApplyProperties();
    FetchAndCacheData();  // startup fetch, before entering the schedule loop

    auto interval = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(m_pollInterval)
    );
    auto nextTick = std::chrono::steady_clock::now() + interval;

    for (;;) {
        std::deque<TriggerRequest> jobs;
        {
            std::unique_lock<std::mutex> lock(m_jobMutex);
            m_jobCv.wait_until(lock, nextTick, [&] {
                return m_stopRequested.load(std::memory_order_acquire) || !m_triggerJobs.empty();
            });
            if (m_stopRequested.load(std::memory_order_acquire))
                return;
            jobs.swap(m_triggerJobs);
        }

        // Apply host -> script trigger callbacks and note any out-of-band
        // fetch request. Safe: only ever runs here, on L's owning thread.
        bool fetchRequested = false;
        bool propertiesApplied = false;
        for (auto& job : jobs) {
            if (job.kind == TriggerRequest::Kind::In && m_onTriggerIn.valid()) {
                auto r = m_onTriggerIn(MakeTitleHandle(job.title), job.recordIndex, job.duration);
                if (!r.valid()) {
                    sol::error e = r;
                    std::cerr << e.what() << std::endl;
                }
            } else if (job.kind == TriggerRequest::Kind::Out && m_onTriggerOut.valid()) {
                auto r = m_onTriggerOut(MakeTitleHandle(job.title));
                if (!r.valid()) {
                    sol::error e = r;
                    std::cerr << e.what() << std::endl;
                }
            } else if (job.kind == TriggerRequest::Kind::FetchRequest) {
                fetchRequested = true;
            } else if (job.kind == TriggerRequest::Kind::PropertiesChanged) {
                // The stored values are already the newest, so one apply
                // covers every property job in this batch.
                if (!propertiesApplied) {
                    ApplyProperties();
                    propertiesApplied = true;
                }
                fetchRequested = true;
            } else if (job.kind == TriggerRequest::Kind::Button) {
                RunButton(job.button);
                fetchRequested = true;
            }
        }

        auto now = std::chrono::steady_clock::now();
        if (fetchRequested) {
            // Out-of-band immediate fetch for GetDataBlocking(). Resync the
            // schedule so the next periodic poll doesn't fire again right away.
            FetchAndCacheData();
            now = std::chrono::steady_clock::now();
            nextTick = now + interval;
        } else if (now >= nextTick) {
            FetchAndCacheData();
            do {
                nextTick += interval;
            } while (nextTick <= now);
        }
        // else: woke early only because jobs arrived; loop back to the same nextTick.
    }
}

void ScriptDataSource::ParseProperties()
{
    sol::object decl = L["_properties"];
    if (decl.get_type() == sol::type::lua_nil) return;
    if (decl.get_type() != sol::type::table) Fail("_properties", "must be a list of tables");

    sol::table list = decl.as<sol::table>();
    std::vector<ScriptProperty> props;
    std::map<std::string, sol::protected_function> buttons;
    std::set<std::string> seen;
    for (size_t i = 1, n = list.size(); i <= n; ++i) {
        sol::object entry = list[i];
        sol::protected_function onClick;
        ScriptProperty p = ParseProperty(entry, static_cast<int>(i), seen, onClick);
        seen.insert(p.name);
        if (p.type == Type::Button) buttons[p.name] = std::move(onClick);
        props.push_back(std::move(p));
    }

    m_buttons = std::move(buttons);
    std::lock_guard<std::mutex> lock(m_propMutex);
    m_properties = std::move(props);
}

void ScriptDataSource::ApplyProperties()
{
    nlohmann::json values;
    {
        std::lock_guard<std::mutex> lock(m_propMutex);
        values = m_values;
    }

    sol::table table = L.create_table();
    for (const ScriptProperty& p : m_properties) {
        if (p.type == Type::Button) continue;
        auto it = values.find(p.name);
        nlohmann::json v = CoerceValue(p, it == values.end() ? nullptr : &*it);
        if (v.is_string()) table[p.name] = v.get<std::string>();
        else if (v.is_boolean()) table[p.name] = v.get<bool>();
        else if (v.is_number_integer()) table[p.name] = v.get<int64_t>();
        else if (v.is_number()) table[p.name] = v.get<double>();
    }
    L["properties"] = table;

    if (m_onPropertiesChanged.valid()) {
        auto r = m_onPropertiesChanged();
        if (!r.valid()) {
            sol::error e = r;
            std::cerr << e.what() << std::endl;
        }
    }
}

void ScriptDataSource::RunButton(const std::string& name)
{
    auto it = m_buttons.find(name);
    if (it == m_buttons.end()) {
        std::cerr << "PressButton: no button named '" << name << "'" << std::endl;
        return;
    }
    auto r = it->second();
    if (!r.valid()) {
        sol::error e = r;
        std::cerr << e.what() << std::endl;
    }
}

std::vector<Record> ScriptDataSource::RunGetData()
{
    if (!m_getData) return {};

    auto result = m_getData();
    if (!result.valid()) {
        sol::error err = result;
        std::cerr << err.what() << std::endl;
        return {};
    }

    if (result.get_type() != sol::type::table) {
        sol::error err = result;
        std::cerr << "Data must be a table (list of objects)" << std::endl;
        return {};
    }

    sol::table table = result;
    std::vector<Record> records;
    records.reserve(table.size());

    for (auto& [i, rowValue] : table) {
        sol::table row = rowValue.as<sol::table>();
        Record rec{};
        for (auto& [k, v] : row) {
            std::string key = k.as<std::string>();
            switch (v.get_type()) {
                case sol::type::number:
                    rec[key] = v.is<int>()
                        ? std::to_string(v.as<int>())
                        : std::to_string(v.as<double>());
                    break;
                case sol::type::string:
                    rec[key] = v.as<std::string>();
                    break;
                case sol::type::boolean:
                    rec[key] = v.as<bool>() ? "true" : "false";
                    break;
                default:
                    break;
            }
        }
        records.push_back(std::move(rec));
    }

    return records;
}

void ScriptDataSource::FetchAndCacheData()
{
    auto records = RunGetData();
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        m_cachedRecords = std::move(records);
        ++m_dataGeneration;
    }
    m_dataCv.notify_all();
}

std::vector<Record> ScriptDataSource::GetData() const
{
    std::lock_guard<std::mutex> lock(m_dataMutex);
    return m_cachedRecords;
}

std::vector<Record> ScriptDataSource::GetDataBlocking() const
{
    // If the worker already gave up (bad path, Lua syntax error, etc.) it has
    // exited for good — see WorkerMain's catch block — so no thread will ever
    // drain a FetchRequest job or bump m_dataGeneration. Enqueueing one anyway
    // would burn the full kInstantFetchTimeout on every call, forever. Return
    // the (permanently empty) cache immediately instead.
    if (m_loadFailed.load(std::memory_order_acquire))
        return GetData();

    std::unique_lock<std::mutex> lock(m_dataMutex);
    uint64_t startGen = m_dataGeneration;
    lock.unlock();

    EnqueueTriggerJob({TriggerRequest::Kind::FetchRequest, TitleRef{}, 0, -1.0});

    lock.lock();
    m_dataCv.wait_for(lock, kInstantFetchTimeout, [&] {
        return m_dataGeneration != startGen;
    });
    return m_cachedRecords;
}

std::string ScriptDataSource::GetLoadError() const
{
    std::lock_guard<std::mutex> lock(m_loadErrorMutex);
    return m_loadError;
}

std::vector<ScriptProperty> ScriptDataSource::Properties() const
{
    std::lock_guard<std::mutex> lock(m_propMutex);
    return m_properties;
}

nlohmann::json ScriptDataSource::PropertyValues() const
{
    std::lock_guard<std::mutex> lock(m_propMutex);
    return m_values;
}

void ScriptDataSource::SetPropertyValues(nlohmann::json values)
{
    if (!values.is_object()) values = nlohmann::json::object();
    {
        std::lock_guard<std::mutex> lock(m_propMutex);
        m_values = std::move(values);
    }
    // After a failed load no worker is left to drain the queue.
    if (m_loadFailed.load(std::memory_order_acquire)) return;
    EnqueueTriggerJob({TriggerRequest::Kind::PropertiesChanged, TitleRef{}, 0, -1.0, {}});
}

void ScriptDataSource::PressButton(const std::string& name)
{
    if (m_loadFailed.load(std::memory_order_acquire)) return;
    EnqueueTriggerJob({TriggerRequest::Kind::Button, TitleRef{}, 0, -1.0, name});
}

void ScriptDataSource::EnqueueTriggerJob(TriggerRequest job) const
{
    {
        std::lock_guard<std::mutex> lock(m_jobMutex);
        m_triggerJobs.push_back(std::move(job));
    }
    m_jobCv.notify_one();
}

std::vector<std::string> ScriptDataSource::DrainOutTriggerRequests()
{
    std::lock_guard<std::mutex> lock(m_outTriggerMutex);
    std::vector<std::string> drained;
    drained.swap(m_pendingOutTriggers);
    return drained;
}

void ScriptDataSource::NotifyTriggerIn(const TitleRef& title, size_t recordIndex, double duration)
{
    EnqueueTriggerJob({TriggerRequest::Kind::In, title, recordIndex, duration});
}

void ScriptDataSource::NotifyTriggerOut(const TitleRef& title)
{
    EnqueueTriggerJob({TriggerRequest::Kind::Out, title, 0, -1.0});
}

void ScriptDataSource::TriggerOut(const std::string& titleId)
{
    std::lock_guard<std::mutex> lock(m_outTriggerMutex);
    m_pendingOutTriggers.push_back(titleId);
}

void ScriptDataSource::SetTitleDirectory(std::vector<TitleRef> titles)
{
    std::lock_guard<std::mutex> lock(m_titleDirMutex);
    m_titleDirectory = std::move(titles);
}

std::vector<TitleRef> ScriptDataSource::TitleDirectory() const
{
    std::lock_guard<std::mutex> lock(m_titleDirMutex);
    return m_titleDirectory;
}

sol::table ScriptDataSource::MakeTitleHandle(const TitleRef& title)
{
    return L.create_table_with("id", title.id, "name", title.name);
}
