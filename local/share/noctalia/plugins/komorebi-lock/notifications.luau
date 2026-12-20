local S = require("./style.luau")
noctalia.setUpdateInterval(12000)
local glyphs = {
    brave="shield-chevron", firefox="brand-firefox", zen="world", chrome="brand-chrome",
    spotify="brand-spotify", discord="brand-discord", vesktop="brand-discord",
    steam="brand-steam", codex="brand-openai", chatgpt="brand-openai", telegram="brand-telegram",
    slack="brand-slack", github="brand-github", mail="mail", gmail="brand-gmail", whatsapp="brand-whatsapp",
    ["code - oss"]="brand-vscode", terminal="terminal", foot="terminal", noctalia="moon-stars",
}
-- Restrict the widget input to app names and counts. No notification text, actions or links.
local query = [[
busctl --user --timeout=2s --json=short call org.freedesktop.Notifications /org/freedesktop/Notifications org.freedesktop.Notifications GetNotifications |
jq -ce '.data[0] | map({app:(.app_name.data // "Application"),id:.id.data}) |
 group_by(.app) | map({app:.[0].app,count:length,latest:(map(.id)|max)}) | sort_by(-.latest)'
]]
local previous
local function render(groups)
    local count = 0
    for _, group in ipairs(groups or {}) do count += group.count end
    local header = ui.row({width = 436, align = "center", justify = "space_between"}, {
        S.line({S.icon("bell", 28), S.label("Notifications", 25, S.ink, "bold")}, 14),
        S.pill({S.label(tostring(count), 20, "on_primary", "bold")}, 56, 36, 15, S.accent),
    })
    local rows = {}
    if count == 0 then
        table.insert(rows, ui.column({width = 462, height = 504, justify = "center", align = "center", gap = 20}, {
            S.icon(groups and "bell-check" or "bell-off", 60, S.soft),
            S.label(groups and "No notifications" or "Notifications unavailable", 22, S.soft),
        }))
    else
        for index, group in ipairs(groups) do
            if index > 6 then break end
            local glyph = glyphs[string.lower(group.app)] or "apps"
            local n = group.count
            local name = group.app
            if index == 6 and #groups > 6 then
                name = tostring(#groups - 5) .. " more apps"
                glyph = "apps"
                for j = 7,#groups do n += groups[j].count end
            end
            local left = S.line({
                S.pill({S.icon(glyph, 32)}, 56, 56, 20, "primary/0.14"),
                ui.column({align = "start", gap = 8}, {
                    S.label(name, 22, S.ink, "bold", 268),
                    S.label(n == 1 and "1 notification" or tostring(n) .. " notifications", 18, S.soft),
                }),
            }, 16)
            table.insert(rows, ui.row({width = 462, height = 86, paddingH = 19, align = "center",
                justify = "space_between", fill = "on_surface/0.065", radius = 19}, {left, S.icon("lock", 20, "on_surface/0.5")}))
        end
    end
    desktopWidget.render(ui.column({width = 510, height = 730, align = "center", paddingV = 32,
        justify = "space_between"}, {
        ui.column({align = "center", gap = 24}, {header, ui.column({gap = 10, align = "center"}, rows)}),
        S.line({S.icon("shield-lock", 21, S.soft), S.label("Previews hidden", 17, S.soft)}, 10),
    }))
end
function update()
    noctalia.runAsync(query, function(result)
        local ok, data = pcall(noctalia.json.decode, result.stdout)
        local key = (ok and result.exitCode == 0) and result.stdout or ""
        if key == previous then return end
        previous = key
        render(key ~= "" and data or nil)
    end)
end
