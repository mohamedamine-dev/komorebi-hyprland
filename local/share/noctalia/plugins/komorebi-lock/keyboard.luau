local S = require("./style.luau")
local done = false
function update()
    if done then return end
    done = true
    noctalia.runAsync({"hyprctl","-j","devices"}, function(result)
        local ok, devices = pcall(noctalia.json.decode,result.stdout or "")
        if not ok or not devices then return end
        for _, k in ipairs(devices.keyboards or {}) do
            if k.main and k.layout and not string.find(k.layout,",") then
                desktopWidget.render(S.pill({S.icon("keyboard",19),S.label(string.upper(k.layout),16,S.ink,"bold")},84,32,16,"surface/0.80"))
                return
            end
        end
    end)
end
