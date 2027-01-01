#include "ui_intern.h"

lv_obj_t *ui_flaeche(lv_obj_t *eltern, int x, int y, int w, int h, uint32_t farbe, lv_opa_t deckkraft, int radius)
{
    lv_obj_t *o = lv_obj_create(eltern);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, lv_color_hex(farbe), 0);
    lv_obj_set_style_bg_opa(o, deckkraft, 0);
    lv_obj_set_style_radius(o, radius, 0);
    ui_setzen(o, x, y);
    return o;
}

void ui_setzen(lv_obj_t *o, int x, int y)
{
    lv_obj_t *p = lv_obj_get_parent(o);
    lv_obj_update_layout(p);
    lv_area_t a;
    lv_obj_get_coords(p, &a);
    const int rand = lv_obj_get_style_border_width(p, 0);
    lv_obj_set_pos(o, x - a.x1 - rand, y - a.y1 - rand);
}

lv_obj_t *ui_glas(lv_obj_t *seite, int x, int y, int w, int h, int radius)
{
    ui_seite_schatten(x, y, w, h, radius, 12, 28, 0x000000, UI_GLAS_SCHATTEN);
    ui_seite_glas(x, y, w, h, radius);
    /* Das Objekt ist unsichtbar und hellt die Fläche nur beim Drücken auf */
    lv_obj_t *o = ui_flaeche(seite, x, y, w, h, 0xFFFFFF, LV_OPA_TRANSP, radius);
    lv_obj_set_style_bg_opa(o, 20, LV_STATE_PRESSED);
    return o;
}

lv_obj_t *ui_text(lv_obj_t *eltern, int x, int mitte_y, const lv_font_t *schrift, uint32_t farbe, const char *text)
{
    lv_obj_t *l = lv_label_create(eltern);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, schrift, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(farbe), 0);
    ui_setzen(l, x, mitte_y - schrift->line_height / 2);
    return l;
}

lv_obj_t *ui_icon(lv_obj_t *eltern, int mitte_x, int mitte_y, const lv_image_dsc_t *icon, uint32_t farbe)
{
    lv_obj_t *i = lv_image_create(eltern);
    lv_image_set_src(i, icon);
    lv_obj_set_style_image_recolor(i, lv_color_hex(farbe), 0);
    lv_obj_set_style_image_recolor_opa(i, LV_OPA_COVER, 0);
    ui_setzen(i, mitte_x - icon->header.w / 2, mitte_y - icon->header.h / 2);
    return i;
}

lv_obj_t *ui_akzentknopf(lv_obj_t *eltern, int x, int y, int groesse, int radius, uint32_t farbe, int leuchten,
                         lv_opa_t leucht_deckkraft, const lv_image_dsc_t *icon)
{
    lv_obj_t *o = ui_flaeche(eltern, x, y, groesse, groesse, farbe, LV_OPA_COVER, radius);
    ui_seite_schatten(x, y, groesse, groesse, radius, 0, leuchten, farbe, leucht_deckkraft);
    ui_icon(o, x + groesse / 2, y + groesse / 2, icon, UI_SCHRIFT_AUF_AKZENT);
    return o;
}
