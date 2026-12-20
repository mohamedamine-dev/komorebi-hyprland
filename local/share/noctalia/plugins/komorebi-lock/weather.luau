local S = require("./style.luau")
local cache = (noctalia.getenv("XDG_CACHE_HOME") or noctalia.expandPath("~/.cache")) .. "/noctalia/weather.json"
noctalia.setUpdateInterval(60000)

-- WMO weather codes from Noctalia's existing forecast cache.
local function condition(code, day)
    if code == 0 then return day and "Clear sky" or "Clear night", day and "sun" or "moon-stars" end
    if code == 1 then return "Mostly clear", day and "sun" or "moon-stars" end
    if code == 2 then return "Partly cloudy", day and "cloud-sun" or "cloud" end
    if code == 3 then return "Overcast", "cloud" end
    if code == 45 or code == 48 then return "Fog", "cloud-fog" end
    if code >= 95 then return "Thunderstorms", "cloud-storm" end
    if code >= 85 or (code >= 71 and code <= 77) then return "Snow", "cloud-snow" end
    if code >= 80 then return "Rain showers", "cloud-rain" end
    if code >= 61 then return "Rain", "cloud-rain" end
    if code >= 51 then return "Drizzle", "cloud-rain" end
    return "Weather", "cloud"
end
local function render(snapshot)
    local current = snapshot and snapshot.current
    if not current or not snapshot.valid or not current.temperature_c
        or os.time() - (snapshot.fetched_at or 0) > 10800 then
        desktopWidget.render(ui.column({align = "center", gap = 20}, {
            S.icon("cloud-off", 62), S.label("Weather unavailable", 23, S.soft),
        }))
        return
    end
    local fahrenheit = noctalia.getSetting("weather.unit") == "imperial"
    local function degrees(c)
        if not c then return "—" end
        return tostring(math.round(fahrenheit and c * 1.8 + 32 or c)) .. "°"
    end
    local today = os.date("%Y-%m-%d")
    local forecast = {}
    for _, day in ipairs(snapshot.forecast_days or {}) do
        if day.date_iso == today then forecast = day; break end
    end
    local name, icon = condition(current.weather_code or -1, current.is_day)
    local temp = degrees(current.temperature_c) .. (fahrenheit and "F" or "C")
    desktopWidget.render(ui.column({align = "center", justify = "center", width = 510, height = 296, gap = 10}, {
        S.label(name, 23, S.soft, "semibold"),
        S.line({S.label(temp, 74, S.ink, "bold"), S.icon(icon, 66)}, 20),
        S.label("Feels like " .. degrees(current.apparent_temperature_c), 24),
        S.line({
            S.line({S.icon("arrow-up", 23), S.label("High " .. degrees(forecast.temperature_max_c), 21, S.soft)}, 6),
            S.line({S.icon("arrow-down", 23), S.label("Low " .. degrees(forecast.temperature_min_c), 21, S.soft)}, 6),
        }, 28),
    }))
end
function update()
    if not noctalia.getSetting("weather.enabled") then render(nil); return end
    noctalia.readFileAsync(cache, function(data)
        local ok, decoded = pcall(noctalia.json.decode, data or "")
        render(ok and decoded and decoded.snapshot or nil)
    end)
end
