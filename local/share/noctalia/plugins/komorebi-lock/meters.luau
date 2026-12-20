local S = require("./style.luau")
local cpu, temp, ram, ramUsed, disk, diskUsed
local lastTotal, lastIdle, lastDisk
local sensor, cpuReady

-- Resolve Linux's dynamic hwmon index at startup. No GPU polling.
for _, name in ipairs(noctalia.listDir("/sys/class/hwmon") or {}) do
    local path = "/sys/class/hwmon/" .. name
    local driver = string.match(noctalia.readFile(path .. "/name") or "", "%w+")
    if driver == "coretemp" or driver == "k10temp" then
        sensor = path .. "/temp1_input"
        break
    end
end
local function meter(icon, title, value, caption, selected)
    local ink = selected and "on_primary" or S.ink
    local muted = selected and "on_primary/0.8" or S.soft
    return ui.column({width = 145, height = 172, fill = selected and "primary" or "on_surface/0.09",
            radius = 21, align = "center", justify = "center", gap = 12}, {
        S.line({S.icon(icon, 23, muted), S.label(title, 19, muted, "bold")}, 7),
        S.label(value and string.format("%.0f%%", value) or "—", 44, ink, "bold"),
        S.label(caption, 17, muted, "semibold"),
    })
end
local function render()
    desktopWidget.render(ui.row({width = 510, height = 214, align = "center", justify = "center", gap = 15}, {
        meter("cpu","CPU",cpu, temp and string.format("%.0f°C", temp) or "Load"),
        meter("circuit-resistor","RAM",ram, ramUsed and string.format("%.1f GiB", ramUsed) or "Used", true),
        meter("database","DISK",disk, diskUsed and string.format("%.0f GiB", diskUsed) or "Used"),
    }))
end

-- Sample while the widget exists so the system-wide monitor can stay off.
noctalia.setUpdateInterval(850)
function update()
    noctalia.readFileAsync("/proc/stat", function(raw)
        local ticks, total = {}, 0
        for n in string.gmatch(string.match(raw or "", "^cpu +([^\n]+)") or "", "%d+") do
            table.insert(ticks, tonumber(n))
            total += tonumber(n)
            if #ticks == 8 then break end -- guest time is already in user and nice
        end
        if #ticks < 5 then return end
        local idle = ticks[4] + ticks[5]
        if lastTotal and total > lastTotal then
            cpu = math.clamp(100 * (1 - (idle-lastIdle)/(total-lastTotal)), 0, 100)
            if not cpuReady then noctalia.setUpdateInterval(10000); cpuReady = true end
        end
        lastTotal, lastIdle = total, idle
        render()
    end)
    noctalia.readFileAsync("/proc/meminfo", function(raw)
        local total = tonumber(string.match(raw or "", "MemTotal:%s*(%d+)"))
        local avail = tonumber(string.match(raw or "", "MemAvailable:%s*(%d+)"))
        if total and total > 0 and avail then
            ram = 100 * (total-avail) / total
            ramUsed = (total-avail) / 2^20
            render()
        end
    end)
    if sensor then
        noctalia.readFileAsync(sensor, function(raw)
            temp = tonumber(raw) and tonumber(raw)/1000 or nil
            render()
        end)
    end
    if not lastDisk or os.time()-lastDisk >= 60 then
        lastDisk = os.time()
        noctalia.runAsync({"df", "-B1", "--output=used,pcent", "/"}, function(result)
            local bytes, pct = string.match(result.stdout, "(%d+)%s+(%d+)%%")
            if bytes then
                diskUsed, disk = tonumber(bytes)/2^30, tonumber(pct)
                render()
            end
        end)
    end
end
