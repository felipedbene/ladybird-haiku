# Evidence — native `<select>` dropdowns (#10)

Built from branch `fix/10-p0` on a native Graviton (c9g.8xlarge) Haiku builder from
canonical AMI `ami-08d98825dd913c94c`. Ladybird chrome driven over WebDriver on the
box's remote app_server desktop (`TARGET_SCREEN=10900`); frames captured with the
on-box `rdcapture.py` remote-desktop client.

Test page: a `<select id="fruit">` with options Apple / Banana (selected) / Cherry,
an `<optgroup label="Citrus">` (Lemon, Orange), and a disabled Grape option; an
`onchange` handler writes the current value into the page.

| File | What it shows |
|---|---|
| `page-before.png` | Page loaded, `select.value = banana`. |
| `dropdown-open.png` | Clicking the `<select>` opens a native `BPopUpMenu` at the control: Apple/Banana/Cherry, the "Citrus" group heading disabled, Lemon/Orange indented beneath it, "Grape (disabled)" greyed. |
| `selecting-cherry.png` | The open menu during item selection. |
| `page-after.png` | After choosing "Cherry": page reads `value = cherry`. |

Observed round-trip (read back via WebDriver after the native selection):

```
select.value = cherry
result text  = value = cherry
change log   = change -> cherry
```

The `change` event fired and the DOM value updated — the page saw the native selection.

Keyboard navigation inside the open menu is handled by Haiku's `BMenu` itself; the
chosen item returns to the engine through the same `select_dropdown_closed()` path as
a mouse pick, so both input methods resolve identically.
