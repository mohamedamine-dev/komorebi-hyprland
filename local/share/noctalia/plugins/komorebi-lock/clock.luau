local S = require("./style.luau")
noctalia.setUpdateInterval(3000)
local last
function update()
    local now = os.time()
    local minute = math.floor(now / 60)
    if minute == last then return end
    last = minute
    local function digits(format, size, stretch, color)
        return ui.label({text = os.date(format, now), fontFamily = S.font, fontSize = size,
            baseline = "inkCentered", fontWeight = "heavy", color = color, shadow = true, scaleY = stretch})
    end
    desktopWidget.render(ui.column({align = "center", justify = "center", gap = 10, width = 470, height = 296}, {
        ui.row({align = "center", justify = "center", height = 177, gap = 6}, {
            digits("%I", 157, 1.39, S.ink),
            ui.column({align = "center", justify = "center", gap = 10}, {
                ui.row({height = 92, align = "center"}, {digits("%M", 86, 1.35, "primary")}),
                S.pill({S.label(os.date("%p", now), 33, "on_primary", "bold")}, 94, 53, 13, "primary")
            }),
        }),
        ui.row({paddingH = 22, height = 43, radius = 16, align = "center", fill = "surface/0.75"}, {
            S.label(string.upper(os.date("%A · %d %b", now)), 22, S.ink, "bold"),
        }),
    }))
end
