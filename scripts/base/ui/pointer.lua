-- SPDX-License-Identifier: MIT
-- Copyright (c) 2026 OpenLF2 contributors

-- Whether the menus draw the original's arrow cursor (pe/lf2_cursor). Builds without a mouse
-- (the host's `hide_pointer` setting, e.g. Switch) leave it out; clicks and touches still work.
local pointer = {hidden = false}

function pointer.configure(options)
    pointer.hidden = options ~= nil and options.hide_pointer == true
end

-- Draws the cursor with `draw(resource, x, y, keyed)` unless it is hidden.
function pointer.draw(draw, x, y)
    if pointer.hidden then return end
    draw("pe/lf2_cursor", math.min(x, 0x307), math.min(y + 2, 0x217), true)
end

return pointer
