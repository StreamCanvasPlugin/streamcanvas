-- `properties` is not available while the script loads, so the end time is
-- computed in callbacks. _on_properties_changed runs once after load.
local end_time = 0

local function restart()
    end_time = os.time() + properties.minutes * 60
end

_properties = {
    { name = "minutes", type = "number", label = "Duration", default = 5,
      min = 0, max = 99, step = 1, suffix = " min" },
    { name = "reset", type = "button", label = "Reset timer",
      on_click = function() restart() end },
}

-- Changing the duration restarts the countdown.
function _on_properties_changed()
    restart()
end

function _on_trigger_in()
    restart()
end

function _get_data()
    local current_time = os.time()
    local remaining_seconds = end_time - current_time

    if remaining_seconds < 0 then
        remaining_seconds = 0
    end

    -- Calculate total minutes and remaining seconds
    local minutes = math.floor(remaining_seconds / 60)
    local seconds = remaining_seconds % 60

    -- Extract digits and convert them directly to strings
    local n0 = tostring(math.floor(minutes / 10)) -- Tens of minutes
    local n1 = tostring(minutes % 10)             -- Units of minutes
    local n2 = tostring(math.floor(seconds / 10)) -- Tens of seconds
    local n3 = tostring(seconds % 10)             -- Units of seconds

    -- Return the list of objects containing the string digits
    return {
        { n0 = n0, n1 = n1, n2 = n2, n3 = n3 }
    }
end
