-- Sunset. Preserve the CachyOS geometry, input and outputs.
hl.config({
    general = { col = {
        active_border = { colors = { "rgba(f79091de)", "rgba(ffcb8ab0)" }, angle = 45 },
        inactive_border = "rgba(47354a70)",
    } },
    decoration = {
        blur = { enabled = true, size = 3, passes = 2, special = false },
        active_opacity = 1.0, inactive_opacity = 0.975,
    },
})
hl.curve("sunsetEase", { type = "bezier", points = { {0.19, 0.88}, {0.26, 1.0} } })
hl.animation({ leaf = "windows", enabled = true, speed = 2.1, bezier = "sunsetEase", style = "popin 96%" })
hl.animation({ leaf = "workspaces", enabled = true, speed = 2.6, bezier = "sunsetEase", style = "slide" })
hl.animation({ leaf = "fade", enabled = true, speed = 1.6, bezier = "sunsetEase" })
