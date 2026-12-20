local S = require("./style.luau")
noctalia.setUpdateInterval(30000)
local release = noctalia.readFile("/etc/os-release") or ""
local distro = string.match("\n" .. release, '%cID="?([%w_-]+)') or "linux"
distro = ({cachyos="CachyOS",arch="Arch",fedora="Fedora",debian="Debian"})[distro] or distro
local user = noctalia.getenv("USER") or "—"
local desktop = noctalia.getenv("XDG_CURRENT_DESKTOP") or "Wayland"
local uptime, battery, plugged = "—", "—", false

-- Braille mark from the local fastfetch profile.
local logo = [[⠀⠀⠀⠀⠀⠀⢀⣿⡀⠀⠀⠀⠀⠀⠀⠀⠀
⠀⠀⠀⠀⠀⢀⣾⣿⡇⠀⠀⠀⠀⠀⢀⣼⡇
⠀⠀⠀⠀⠀⣸⣿⣿⡇⠀⠀⠀⠀⣴⣿⣿⠃
⠀⠀⠀⠀⢠⣿⣿⣿⣇⠀⠀⢀⣾⣿⣿⣿⠀
⠀⠀⠀⣴⣿⣿⣿⣿⣿⣿⣷⣿⣿⣿⣿⡟⠀
⠀⠀⢰⡿⠉⠀⡜⣿⣿⣿⡿⠿⢿⣿⣿⠃⠀
⠒⠒⠸⣿⣄⡘⣃⣿⣿⡟⢰⠃⠀⢹⣿⡇⠀
⠚⠉⠀⠈⠻⣿⣿⣿⣿⣿⣮⣤⣤⣿⡟⠁⠀
⠀⠀⠀⠀⠀⠀⠈⠙⠛⠛⠛⠛⠛⠁⠀⠒⠤
⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠀⠑⠀⠀]]

local power = "/sys/class/power_supply/"
local ac, bat
for _, item in ipairs(noctalia.listDir(power) or {}) do
    local kind = noctalia.readFile(power .. item .. "/type") or ""
    if string.find(kind, "Battery") then bat = power .. item .. "/capacity" end
    if string.find(kind, "Mains") then ac = power .. item .. "/online" end
end
if not bat then battery = "AC" end

local function render()
    local rows = {}
    for i, pair in ipairs({{"WM",desktop},{"USER",user},{"UP",uptime},{"BATT",battery}}) do
        rows[i] = ui.row({align = "center", gap = 12}, {
            ui.row({width = 65}, {S.label(pair[1], 20, S.accent, "bold")}),
            S.label(pair[2], 21, S.ink, "semibold", 138),
            i == 4 and plugged and S.icon("plug", 22, S.accent) or nil,
        })
    end
    local swatches = {}
    for _, role in ipairs({"on_surface/0.18", "outline_variant", "tertiary", "secondary",
                            "primary", "on_surface_variant", "on_surface"}) do
        table.insert(swatches, ui.box({width = 37, height = 37, radius = 19, fill = role}))
    end
    desktopWidget.render(ui.column({width = 510, height = 368, justify = "center", align = "center", gap = 12}, {
        ui.row({width = 416, align = "center", gap = 14}, {
            S.pill({S.icon("terminal", 28, "on_primary")}, 42, 42, 13, S.accent),
            S.label("fastfetch", 23, S.ink, "bold"), ui.spacer({flexGrow = 1}), S.label(distro, 19, S.soft),
        }),
        ui.row({width = 416, gap = 55, align = "center"}, {
            ui.row({width = 146, align = "center", justify = "center"}, {
                ui.label({text = logo, fontFamily = S.font, fontWeight = "bold", fontSize = 14, color = S.ink, scaleX = 1.06, scaleY = 0.86})
            }),
            ui.column({gap = 13, align = "start"}, rows),
        }),
        S.line(swatches, 23)
    }))
end
function update()
    noctalia.readFileAsync("/proc/uptime", function(raw)
        local seconds = tonumber(string.match(raw or "", "^[%d.]+"))
        if seconds then
            local h, m = math.floor(seconds/3600), math.floor(seconds/60)%60
            uptime = h > 0 and string.format("%dh %02dm",h,m) or string.format("%dm",m)
        end
        render()
    end)
    if ac then noctalia.readFileAsync(ac, function(raw)
        plugged = tonumber(raw) == 1
        render()
    end) end
    if bat then noctalia.readFileAsync(bat, function(raw)
        battery = tonumber(raw) and tostring(tonumber(raw)) .. "%" or "AC"
        render()
    end)
end
end
