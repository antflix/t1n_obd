#pragma once
// LVGL owns PRESSED on touch-down and clears it on RELEASED / PRESS_LOST.
// Keep actions on CLICKED. Shared state styles need no callback or manual redraw.
static void p4PressFeedback(lv_obj_t *o){
 static_assert(LV_THEME_DEFAULT_TRANSITION_TIME==0,"Native press feedback must not animate");
 static lv_style_t pressed,disabledPressed;
 static bool ready=false;
 if(!ready){
  lv_style_init(&pressed);
  lv_style_set_outline_width(&pressed,3);
  lv_style_set_outline_pad(&pressed,-5); // Inset: keep selection/alert border visible.
  lv_style_set_outline_color(&pressed,lv_color_hex(0xe2f0f6));
  lv_style_set_outline_opa(&pressed,LV_OPA_COVER);
  // Keep the original fill, text, semantic colors and shadow while pressed.
  lv_style_set_color_filter_opa(&pressed,LV_OPA_TRANSP);
  // The default button theme grows by 3px; feedback stays inside its old box.
  lv_style_set_transform_width(&pressed,0);
  lv_style_set_transform_height(&pressed,0);
  lv_style_init(&disabledPressed);
  lv_style_set_outline_opa(&disabledPressed,LV_OPA_TRANSP);
  ready=true;
 }
 lv_obj_add_style(o,&pressed,LV_PART_MAIN|LV_STATE_PRESSED);
 lv_obj_add_style(o,&disabledPressed,LV_PART_MAIN|LV_STATE_PRESSED|LV_STATE_DISABLED);
}
