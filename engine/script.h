// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Diego Lopes <diego95lopes@gmail.com>

#pragma once

#include <nlohmann/json.hpp>
#include <sol/sol.hpp>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "data-source.h"

// One setting a script declares in its `_properties` global. The host builds
// a form from these and stores the values; the script reads them from the
// `properties` global. Buttons have no value.
struct ScriptProperty {
    enum class Type { String, Number, Slider, Boolean, File, Choice, Button } type{Type::String};
    std::string name, label, tooltip;
    nlohmann::json defaultValue;
    double min{-1e9}, max{1e9}, step{1};  // Number, Slider
    int decimals{0};                      // Number, Slider
    std::string prefix, suffix;           // Number, Slider
    std::string pattern, mask, placeholder;  // String
    std::string filter;                      // File
    std::vector<std::string> options;        // Choice
};

// Runs a Lua script as an IDataSource, on its own dedicated worker thread.
//
// The worker thread owns `L` (and every sol object derived from it)
// exclusively for the lifetime of the instance — nothing on that state is
// ever touched from the host/tick thread. `GetData()`/`GetDataBlocking()`
// (called from the host thread) only ever touch small thread-safe caches;
// see script.cpp for the full cross-thread contract.
class ScriptDataSource : public IDataSource {
public:
    std::string scriptFilePath;

    // `values` are the saved property values (a JSON object, keyed by name).
    // They are needed before the first fetch.
    explicit ScriptDataSource(const std::string& path, nlohmann::json values = nlohmann::json::object());
    ~ScriptDataSource() override;
    ScriptDataSource(const ScriptDataSource&) = delete;
    ScriptDataSource& operator=(const ScriptDataSource&) = delete;

    std::vector<Record> GetData() const override;
    std::vector<Record> GetDataBlocking() const override;
    std::string GetFilePath() const override
    {
        return scriptFilePath;
    }

    std::vector<std::string> DrainOutTriggerRequests() override;
    void NotifyTriggerIn(const TitleRef& title, size_t recordIndex, double duration) override;
    void NotifyTriggerOut(const TitleRef& title) override;
    void SetTitleDirectory(std::vector<TitleRef> titles) override;

    // Set if the script failed to load/parse; safe to call from any thread.
    bool LoadFailed() const { return m_loadFailed.load(std::memory_order_acquire); }
    std::string GetLoadError() const;

    // Declared properties; empty until the script has loaded. Any thread.
    std::vector<ScriptProperty> Properties() const;
    // Saved values, including ones that match no declaration. Any thread.
    nlohmann::json PropertyValues() const;
    // Replaces the saved values (a non-object becomes an empty object). The
    // worker applies them, calls _on_properties_changed and fetches once.
    void SetPropertyValues(nlohmann::json values);
    // Runs the button's `on_click`, then fetches once.
    void PressButton(const std::string& name);

private:
    // ── worker-thread-owned; never touched from the host/tick thread ──────
    sol::state L;
    sol::protected_function m_getData;
    sol::protected_function m_onTriggerIn;
    sol::protected_function m_onTriggerOut;
    sol::protected_function m_onPropertiesChanged;
    // Button callbacks. Declared after `L` so they are destroyed before it.
    std::map<std::string, sol::protected_function> m_buttons;
    double m_pollInterval{0.25};  // seconds; from optional Lua global `_poll_interval`

    void WorkerMain();
    std::vector<Record> RunGetData();
    void FetchAndCacheData();

    // Reads `_properties` (throws sol::error on an invalid entry), fills
    // m_buttons and publishes m_properties.
    void ParseProperties();
    // Builds the `properties` global from the saved values, then calls
    // _on_properties_changed.
    void ApplyProperties();
    void RunButton(const std::string& name);

    // `{ id = ..., name = ... }` — the only shape a Title ever takes in Lua.
    // Worker thread only (it touches L).
    sol::table MakeTitleHandle(const TitleRef& title);

    // Lua-bound global `trigger_out(title)` (script -> host). Only ever
    // called on the worker thread; must not touch a Title directly (see
    // script.cpp) — a source only ever holds TitleRef copies, handed to it by
    // Scene. `titleId` is a Title uuid, or empty for the bare `trigger_out()`
    // form (the "every title reading this source" sentinel — see
    // DrainOutTriggerRequests). There is deliberately no `trigger_in`
    // counterpart: whether a title is on-screen at all is the host's call, so
    // a script asking to be *shown* is not something the engine can honour
    // meaningfully. Scripts still learn about every show/hide through
    // _on_trigger_in(title, ...)/_on_trigger_out(title).
    void TriggerOut(const std::string& titleId);

    // Lua-bound `scene.find_titles(name)` / `scene.titles()` (worker thread):
    // reads the directory Scene last published (see SetTitleDirectory).
    std::vector<TitleRef> TitleDirectory() const;

    // ── cross-thread: last-fetched data, with a generation counter so
    //    GetDataBlocking() can wait for a specific fresh fetch to land ──────
    mutable std::mutex m_dataMutex;
    mutable std::condition_variable m_dataCv;
    mutable std::vector<Record> m_cachedRecords;
    mutable uint64_t m_dataGeneration{0};

    // Shape of every inbound cross-thread message (host -> script): a FIFO
    // job-queue element, with `FetchRequest` folded in here rather than
    // tracked as a separate flag. `title` is which Title a Kind::In/Out job
    // is for, forwarded as the leading `{id=, name=}` table argument to
    // _on_trigger_in/_on_trigger_out — unused for FetchRequest.
    struct TriggerRequest {
        enum class Kind { None, In, Out, FetchRequest, PropertiesChanged, Button } kind{Kind::None};
        TitleRef title;
        size_t recordIndex{0};
        double duration{-1.0};
        std::string button;  // Kind::Button: the property name
    };

    // ── cross-thread: pending outbound trigger_out(title) requests
    //    (script -> host), drained via DrainOutTriggerRequests() and applied
    //    by Scene::Tick — this source only ever queues them. A vector rather
    //    than a single flag: more than one distinct request (e.g. two
    //    different titles, or one title and the bare all-titles form) can be
    //    pending at once between two drains.
    mutable std::mutex m_outTriggerMutex;
    mutable std::vector<std::string> m_pendingOutTriggers;

    // ── cross-thread: the Scene's Title directory (host -> script), pushed
    //    by Scene::Tick whenever it changes and read by the Lua `scene` table
    //    on the worker thread ─────────────────────────────────────────────
    mutable std::mutex m_titleDirMutex;
    std::vector<TitleRef> m_titleDirectory;

    // ── cross-thread: inbound job queue (host -> script), consumed by the
    //    worker thread; a FetchRequest job requests an immediate out-of-band
    //    fetch for GetDataBlocking() ───────────────────────────────────────
    mutable std::mutex m_jobMutex;
    mutable std::condition_variable m_jobCv;
    mutable std::deque<TriggerRequest> m_triggerJobs;
    void EnqueueTriggerJob(TriggerRequest job) const;

    // ── cross-thread: declarations (written once by the worker) and saved
    //    values (written by SetPropertyValues). The worker reads
    //    m_properties without the lock, since only it writes it ───────────
    mutable std::mutex m_propMutex;
    std::vector<ScriptProperty> m_properties;
    nlohmann::json m_values;

    // ── load-failure reporting ──────────────────────────────────────────
    std::atomic<bool> m_loadFailed{false};
    mutable std::mutex m_loadErrorMutex;
    std::string m_loadError;

    // ── lifecycle ────────────────────────────────────────────────────────
    std::thread m_worker;
    std::atomic<bool> m_stopRequested{false};
};
