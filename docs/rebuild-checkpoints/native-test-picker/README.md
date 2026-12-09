# Native scanner test picker
Scoped patch for the isolated reconstruction, atop the catalog slice 1 and native audio checkpoints. This is not a release and does not include any new vehicle commands.

- Uses the [LVGL 8.3 dropdown](https://docs.lvgl.io/8.3/_downloads/39cea4971f327964c804e4e6bc96bfb4/LVGL.pdf#page=552) with the shared enabled-output catalog.
- Full-width preview and setup, one Start button, no routine stop, observation widgets, or source fields.
- Real multi-stage prompts retain their next action. A separate recovery panel is visible only when the existing runner cannot confirm release. Runtime command routing, release, persistence and Web are unchanged.
- Native software framebuffer all modes passed; verified selection is inert, no repeated start while pending, next/recovery dispatch, and unchanged sound/critical visual alert controls. No ESP connection.
