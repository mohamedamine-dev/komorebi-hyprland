-- Paint beneath the native media controls so clicks always reach the player.
local S = require("./style.luau")
noctalia.setUpdateInterval(3000)
local last
function update()
    local player = noctalia.mediaPlayer()
    local state = "idle"
    if player then state = (player.artUrl or "") == "" and "no-cover" or "cover" end
    if state == last then return end
    last = state
    local record = S.pill({S.icon("vinyl", 64, S.accent)}, 96, 96, 48, "primary/0.12")
    if state == "idle" then
        desktopWidget.render(ui.column({width = 510, height = 256, gap = 23, justify = "center", align = "center"},
            {record, S.label("Nothing playing", 25, S.soft, "semibold")}))
    else
        desktopWidget.render(ui.row({width = 510, height = 256, align = "center", paddingH = 67},
            state == "no-cover" and {record} or {}))
    end
end
