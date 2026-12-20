local M = {}
M.font = "Noto Sans Mono"
M.ink = "on_surface"
M.soft = "on_surface/0.71"
M.accent = "primary"
function M.label(text, size, color, weight, maxWidth)
    return ui.label({
        text = text, fontSize = size, fontFamily = M.font,
        fontWeight = weight or "medium", color = color or M.ink,
        baseline = "inkCentered", maxLines = 1, maxWidth = maxWidth,
    })
end
function M.icon(name, size, color)
    return ui.glyph({name = name, size = size, color = color or M.accent})
end
function M.line(children, gap)
    return ui.row({align = "center", justify = "center", gap = gap or 12}, children)
end
function M.pill(children, w, h, r, fill)
    return ui.row({align = "center", justify = "center", gap = 8, width = w, height = h,
        radius = r, fill = fill or "on_surface/0.08"}, children)
end
return M
