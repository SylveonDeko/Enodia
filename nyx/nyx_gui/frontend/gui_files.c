/*
 * Copyright (C) 2026 SylveonDeko
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms and conditions of the GNU General Public License,
 * version 2, as published by the Free Software Foundation.
 *
 * This program is distributed in the hope it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <string.h>

#include <bdk.h>

#include "gui.h"
#include "gui_files.h"

#define FB_PATH_MAX   1024
#define FB_MAX_ITEMS  2048
#define FB_SHOW_MAX   1000
#define ED_EDIT_MAX   SZ_64K

#define KEY_LEFT  "\xE2\x86\x90"
#define KEY_UP    "\xE2\x86\x91"
#define KEY_RIGHT "\xE2\x86\x92"
#define KEY_DOWN  "\xE2\x86\x93"

enum
{
	FB_OP_OPEN,
	FB_OP_RENAME,
	FB_OP_COPY,
	FB_OP_MOVE,
	FB_OP_DELETE,
	FB_OP_RESTORE,
	FB_OP_CLOSE
};

typedef struct _fb_item_t
{
	char *name;
	u32   size;
	bool  dir;
} fb_item_t;

static struct
{
	char path[FB_PATH_MAX];
	fb_item_t *items;
	char *names;
	u32 count;
	u32 sel;
	u32 ops[8];
	bool prompt_mkdir;
	char clip[FB_PATH_MAX];
	bool clip_move;
	bool clip_dir;
	lv_image_dsc_t *image;
	lv_obj_t *paste_btn;
	lv_obj_t *win;
	lv_obj_t *list;
	lv_obj_t *prompt_ta;
} fb;

static struct
{
	char path[FB_PATH_MAX];
	bool crlf;
	bool dirty;
	bool readonly;
	lv_obj_t *ta;
	lv_obj_t *kb;
} ed;

static const char * const kb_map_lower[] = {
	"1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=", "\n",
	"q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "[", "]", "\\", "\n",
	"a", "s", "d", "f", "g", "h", "j", "k", "l", ";", "'", "Delete", "\n",
	"Shift", "z", "x", "c", "v", "b", "n", "m", ",", ".", "/", "Enter", "\n",
	KEY_LEFT, KEY_UP, KEY_DOWN, KEY_RIGHT, " ", "Hide", ""
};

static const char * const kb_map_upper[] = {
	"!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "_", "+", "\n",
	"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "{", "}", "|", "\n",
	"A", "S", "D", "F", "G", "H", "J", "K", "L", ":", "\"", "Delete", "\n",
	"Shift", "Z", "X", "C", "V", "B", "N", "M", "<", ">", "?", "Enter", "\n",
	KEY_LEFT, KEY_UP, KEY_DOWN, KEY_RIGHT, " ", "Hide", ""
};

#define KB_NR LV_BUTTONMATRIX_CTRL_NO_REPEAT

static const lv_buttonmatrix_ctrl_t kb_ctrl[] = {
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
	1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2,
	2 | KB_NR, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 | KB_NR,
	2, 2, 2, 2, 8, 2 | KB_NR
};

static void _kb_set_shift(lv_obj_t *kb, bool shift)
{
	lv_buttonmatrix_set_map(kb, shift ? kb_map_upper : kb_map_lower);
	lv_buttonmatrix_set_ctrl_map(kb, kb_ctrl);
	if (shift)
		lv_buttonmatrix_set_button_ctrl(kb, 37, LV_BUTTONMATRIX_CTRL_CHECKED);
}

static void _kb_event(lv_event_t *e)
{
	lv_obj_t *kb = lv_event_get_current_target_obj(e);
	lv_obj_t *ta = lv_obj_get_user_data(kb);
	u32 id = lv_buttonmatrix_get_selected_button(kb);

	if (!ta || id == LV_BUTTONMATRIX_BUTTON_NONE)
		return;

	const char *txt = lv_buttonmatrix_get_button_text(kb, id);
	bool shift = lv_buttonmatrix_get_map(kb) == (const char * const *)kb_map_upper;

	if (!strcmp(txt, "Shift"))
		_kb_set_shift(kb, !shift);
	else if (!strcmp(txt, "Delete"))
		lv_textarea_delete_char(ta);
	else if (!strcmp(txt, "Enter"))
		lv_textarea_add_char(ta, '\n');
	else if (!strcmp(txt, "Hide"))
		lv_obj_set_hidden(kb, true);
	else if (!strcmp(txt, KEY_LEFT))
		lv_textarea_cursor_left(ta);
	else if (!strcmp(txt, KEY_RIGHT))
		lv_textarea_cursor_right(ta);
	else if (!strcmp(txt, KEY_UP))
		lv_textarea_cursor_up(ta);
	else if (!strcmp(txt, KEY_DOWN))
		lv_textarea_cursor_down(ta);
	else
	{
		lv_textarea_add_text(ta, txt);
		if (shift)
			_kb_set_shift(kb, false);
	}
}

static void _kb_ta_click(lv_event_t *e)
{
	lv_obj_t *kb = lv_event_get_user_data(e);
	lv_obj_set_hidden(kb, false);
}

lv_obj_t *nyx_keyboard_create(lv_obj_t *parent, lv_obj_t *ta)
{
	lv_obj_t *kb = lv_buttonmatrix_create(parent);
	lv_obj_set_size(kb, LV_PCT(100), LV_DPI * 27 / 10);
	lv_obj_set_style_pad_all(kb, LV_DPI / 20, 0);
	lv_obj_set_style_pad_gap(kb, LV_DPI / 20, 0);
	lv_obj_set_style_bg_color(kb, nyx_pal.bg_light, 0);
	lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(kb, nyx_pal.bar, LV_PART_ITEMS);
	lv_obj_set_style_bg_opa(kb, LV_OPA_COVER, LV_PART_ITEMS);
	lv_obj_set_style_bg_color(kb, nyx_pal.accent, LV_PART_ITEMS | LV_STATE_PRESSED);
	lv_obj_set_style_bg_color(kb, nyx_pal.accent, LV_PART_ITEMS | LV_STATE_CHECKED);
	lv_obj_set_style_text_color(kb, lv_color_white(), LV_PART_ITEMS);
	lv_obj_set_style_radius(kb, nyx_radius(8), LV_PART_ITEMS);
	lv_obj_set_user_data(kb, ta);
	_kb_set_shift(kb, false);
	lv_obj_add_event_cb(kb, _kb_event, LV_EVENT_VALUE_CHANGED, NULL);

	if (ta)
		lv_obj_add_event_cb(ta, _kb_ta_click, LV_EVENT_CLICKED, kb);

	return kb;
}

static bool _sd_begin(bool *mounted_here)
{
	*mounted_here = false;
	if (sd_get_card_mounted())
		return true;

	if (sd_mount())
		return false;

	*mounted_here = true;

	return true;
}

static void _sd_end(bool mounted_here)
{
	if (mounted_here)
		sd_unmount();
}

static void _path_join(char *dst, const char *dir, const char *name)
{
	if (dir[0])
		s_printf(dst, "%s/%s", dir, name);
	else
		strcpy(dst, name);
}

static bool _is_text_name(const char *name)
{
	static const char * const exts[] = { ".ini", ".txt", ".log", ".json", ".cfg", ".conf", ".md", ".bak", NULL };

	const char *dot = strrchr(name, '.');
	if (!dot)
		return false;

	for (u32 i = 0; exts[i]; i++)
		if (!strcasecmp(dot, exts[i]))
			return true;

	return false;
}

static bool _is_bmp_name(const char *name)
{
	const char *dot = strrchr(name, '.');

	return dot && !strcasecmp(dot, ".bmp");
}

static void _size_text(char *dst, u32 size)
{
	if (size < SZ_1K)
		s_printf(dst, "%d B", size);
	else if (size < SZ_1M)
		s_printf(dst, "%d KB", size / SZ_1K);
	else if (size < SZ_1G)
		s_printf(dst, "%d MB", size / SZ_1M);
	else
		s_printf(dst, "%d.%d GB", size / SZ_1G, (size % SZ_1G) * 10 / SZ_1G);
}

static void _fb_refresh_if_open();

static void _ed_set_dirty(lv_event_t *e)
{
	ed.dirty = true;
}

static lv_result_t _ed_save_action(lv_obj_t *btn)
{
	const char *text = lv_textarea_get_text(ed.ta);
	u32 len = strlen(text);
	char *buf = text && ed.crlf ? malloc(len * 2 + 1) : NULL;
	u32 out = len;

	if (buf)
	{
		out = 0;
		for (u32 i = 0; i < len; i++)
		{
			if (text[i] == '\n')
				buf[out++] = '\r';
			buf[out++] = text[i];
		}
	}

	char *bak = malloc(FB_PATH_MAX + 8);
	s_printf(bak, "%s.bak", ed.path);

	int res = 1;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		f_unlink(bak);
		bool moved = !f_rename(ed.path, bak);
		res = sd_save_to_file(buf ? buf : text, out, ed.path);
		if (res && moved)
			f_rename(bak, ed.path);
		_sd_end(mounted_here);
	}

	free(bak);
	free(buf);

	if (!res)
		ed.dirty = false;

	nyx_toast(res ? "Failed to save" : "Saved");

	return LV_RESULT_OK;
}

static lv_result_t _ed_discard_action(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);

	if (!btn_idx)
	{
		lv_obj_t *ta = ed.ta;
		ed.ta = NULL;
		nyx_win_close_action(ta);
		_fb_refresh_if_open();
	}

	return LV_RESULT_INVALID;
}

static lv_result_t _ed_close_action(lv_obj_t *btn)
{
	static const char * const mbox_btns[] = { "Discard", "Cancel", "" };

	if (ed.dirty && !ed.readonly)
	{
		nyx_mbox_create("Discard your changes?", mbox_btns, _ed_discard_action, LV_HOR_RES / 3);
		return LV_RESULT_OK;
	}

	ed.ta = NULL;

	nyx_win_close_action(btn);
	_fb_refresh_if_open();

	return LV_RESULT_INVALID;
}

lv_result_t nyx_edit_file(const char *path)
{
	bool mounted_here;
	if (!_sd_begin(&mounted_here))
	{
		nyx_toast("Failed to mount the SD card");
		return LV_RESULT_OK;
	}

	FIL fp;
	if (f_open(&fp, path, FA_READ))
	{
		_sd_end(mounted_here);
		nyx_toast("Failed to open");
		return LV_RESULT_OK;
	}

	u32 size = f_size(&fp);
	u32 skip = size > ED_EDIT_MAX ? size - ED_EDIT_MAX : 0;
	u32 len = size - skip;
	char *data = zalloc(len + 1);
	f_lseek(&fp, skip);
	f_read(&fp, data, len, NULL);
	f_close(&fp);
	_sd_end(mounted_here);

	if (strlen(data) != len)
	{
		free(data);
		nyx_toast("Not a text file");
		return LV_RESULT_OK;
	}

	strcpy(ed.path, path);
	ed.crlf = false;
	ed.dirty = false;
	ed.readonly = skip != 0;

	u32 out = 0;
	for (u32 i = 0; i < len; i++)
	{
		if (data[i] == '\r')
		{
			ed.crlf = true;
			continue;
		}
		data[out++] = data[i];
	}
	data[out] = 0;

	char *text = data;
	if (skip)
	{
		char *nl = strchr(data, '\n');
		if (nl)
			text = nl + 1;
	}

	const char *name = strrchr(path, '/');
	name = name ? name + 1 : path;

	char *title = malloc(FB_PATH_MAX + 64);
	s_printf(title, "%s %s%s", ed.readonly ? SYMBOL_FILE : SYMBOL_EDIT, name, ed.readonly ? " (last 64 KB)" : "");
	lv_obj_t *win = nyx_create_standard_window(title, _ed_close_action);
	free(title);

	lv_obj_set_flex_flow(win, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_scrollable(win, false);
	lv_obj_set_style_pad_row(win, LV_DPI / 10, 0);

	ed.ta = lv_textarea_create(win);
	lv_obj_set_width(ed.ta, LV_PCT(100));
	lv_obj_set_flex_grow(ed.ta, 1);
	lv_obj_add_style(ed.ta, &nyx_st.mono, 0);
	lv_obj_set_style_bg_color(ed.ta, nyx_pal.bar, 0);
	lv_obj_set_style_bg_opa(ed.ta, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(ed.ta, 0, 0);
	lv_textarea_set_text(ed.ta, text);
	lv_textarea_set_cursor_pos(ed.ta, ed.readonly ? LV_TEXTAREA_CURSOR_LAST : 0);
	free(data);

	if (!ed.readonly)
	{
		ed.kb = nyx_keyboard_create(win, ed.ta);
		lv_obj_set_hidden(ed.kb, true);
		lv_obj_add_event_cb(ed.ta, _ed_set_dirty, LV_EVENT_VALUE_CHANGED, NULL);
		nyx_win_add_btn(win, SYMBOL_SAVE" Save", _ed_save_action);
	}
	else
	{
		lv_textarea_set_cursor_click_pos(ed.ta, false);
		lv_obj_update_layout(win);
		lv_textarea_set_cursor_pos(ed.ta, LV_TEXTAREA_CURSOR_LAST);
		lv_obj_scroll_to_y(ed.ta, LV_COORD_MAX, LV_ANIM_OFF);
	}

	return LV_RESULT_OK;
}

static void _fb_free()
{
	free(fb.items);
	free(fb.names);
	fb.items = NULL;
	fb.names = NULL;
	fb.count = 0;
}

static bool _fb_before(fb_item_t *a, fb_item_t *b)
{
	if (a->dir != b->dir)
		return a->dir;

	return strcasecmp(a->name, b->name) < 0;
}

static void _fb_read_dir()
{
	_fb_free();

	fb.items = zalloc(sizeof(fb_item_t) * FB_MAX_ITEMS);
	fb.names = zalloc(FB_MAX_ITEMS * 256);

	bool mounted_here;
	if (!_sd_begin(&mounted_here))
		return;

	DIR dir;
	FILINFO fno;
	if (f_opendir(&dir, fb.path))
		fb.path[0] = 0;
	else
		f_closedir(&dir);

	if (!f_opendir(&dir, fb.path))
	{
		while (fb.count < FB_MAX_ITEMS && !f_readdir(&dir, &fno) && fno.fname[0])
		{
			fb_item_t *item = &fb.items[fb.count];
			item->name = fb.names + fb.count * 256;
			strcpy(item->name, fno.fname);
			item->size = fno.fsize;
			item->dir  = fno.fattrib & AM_DIR;
			fb.count++;
		}
		f_closedir(&dir);
	}

	_sd_end(mounted_here);

	for (u32 i = 1; i < fb.count; i++)
	{
		fb_item_t tmp = fb.items[i];
		s32 j = i - 1;
		while (j >= 0 && _fb_before(&tmp, &fb.items[j]))
		{
			fb.items[j + 1] = fb.items[j];
			j--;
		}
		fb.items[j + 1] = tmp;
	}
}

static lv_result_t _fb_item_action(lv_obj_t *btn);
static lv_result_t _fb_dir_edit_action(lv_obj_t *btn);

static void _fb_refresh()
{
	_fb_read_dir();

	char *title = malloc(FB_PATH_MAX + 16);
	s_printf(title, SYMBOL_DIRECTORY" sd:/%s", fb.path);
	lv_label_set_text(lv_obj_get_child(nyx_win_get_header(fb.win), 0), title);
	free(title);

	lv_obj_clean(fb.list);

	char size[32];
	u32 shown = MIN(fb.count, FB_SHOW_MAX);
	for (u32 i = 0; i < shown; i++)
	{
		fb_item_t *item = &fb.items[i];
		const char *sym = item->dir ? SYMBOL_DIRECTORY : _is_text_name(item->name) ? SYMBOL_FILE_CODE : _is_bmp_name(item->name) ? SYMBOL_CAMERA : SYMBOL_FILE;

		lv_obj_t *row = nyx_list_add(fb.list, sym, NULL, _fb_item_action);
		lv_obj_t *icon = lv_obj_get_child(row, 0);
		lv_obj_set_width(icon, 28);
		lv_obj_set_style_text_align(icon, LV_TEXT_ALIGN_CENTER, 0);
		lv_obj_t *label = lv_obj_get_child(row, -1);
		lv_label_set_recolor(label, false);
		lv_label_set_text(label, item->name);
		nyx_obj_set_idx(row, i);

		if (item->dir)
		{
			lv_obj_t *more = nyx_btn_create(row, SYMBOL_EDIT, _fb_dir_edit_action);
			lv_obj_set_size(more, LV_DPI * 9 / 10, LV_DPI * 44 / 100);
			lv_obj_set_style_pad_all(more, 0, 0);
			lv_obj_center(nyx_btn_get_label(more));
			nyx_obj_set_idx(more, i);
		}
		else
		{
			_size_text(size, item->size);
			lv_obj_t *sz = nyx_label_create(row, size);
			lv_obj_add_style(sz, &nyx_st.hint, 0);
		}
	}

	if (!fb.count)
		nyx_list_add(fb.list, NULL, "Empty folder", NULL);
	else if (fb.count > shown)
		nyx_list_add(fb.list, NULL, "#FFDD00 Only the first 1000 items are shown.#", NULL);

	lv_obj_scroll_to_y(fb.list, 0, LV_ANIM_OFF);
}

static void _fb_refresh_if_open()
{
	if (fb.list)
		_fb_refresh();
}

static void _fb_sel_path(char *dst)
{
	_path_join(dst, fb.path, fb.items[fb.sel].name);
}

static int _fb_copy(const char *src, const char *dst)
{
	FIL in, out;
	if (f_open(&in, src, FA_READ))
		return 1;
	if (f_open(&out, dst, FA_CREATE_ALWAYS | FA_WRITE))
	{
		f_close(&in);
		return 1;
	}

	f_expand(&out, f_size(&in), 1);

	int res = 0;
	u8 *buf = malloc(SZ_1M);
	for (;;)
	{
		UINT rd = 0, wr = 0;
		res = f_read(&in, buf, SZ_1M, &rd);
		if (res || !rd)
			break;
		res = f_write(&out, buf, rd, &wr);
		if (res || wr != rd)
		{
			res = 1;
			break;
		}
	}
	free(buf);

	f_close(&in);
	f_close(&out);

	if (res)
		f_unlink(dst);

	return res;
}

/// Deletes a folder and everything in it. The path buffer must hold FB_PATH_MAX bytes.
static int _fb_delete_tree(char *path)
{
	DIR dir;
	FILINFO fno;
	int res = f_opendir(&dir, path);
	if (res)
		return res;

	u32 len = strlen(path);
	while (!(res = f_readdir(&dir, &fno)) && fno.fname[0])
	{
		if (len + strlen(fno.fname) + 2 >= FB_PATH_MAX)
		{
			res = FR_INVALID_NAME;
			break;
		}

		s_printf(path + len, "/%s", fno.fname);
		f_chmod(path, 0, AM_RDO);
		res = (fno.fattrib & AM_DIR) ? _fb_delete_tree(path) : f_unlink(path);
		path[len] = 0;
		if (res)
			break;
	}
	f_closedir(&dir);

	if (!res)
		res = f_unlink(path);

	return res;
}

/// Copies a folder and everything in it. Both path buffers must hold FB_PATH_MAX bytes.
static int _fb_copy_tree(char *src, char *dst)
{
	DIR dir;
	FILINFO fno;
	int res = f_mkdir(dst);
	if (res)
		return res;

	res = f_opendir(&dir, src);
	if (res)
		return res;

	u32 src_len = strlen(src);
	u32 dst_len = strlen(dst);
	while (!(res = f_readdir(&dir, &fno)) && fno.fname[0])
	{
		u32 len = strlen(fno.fname);
		if (src_len + len + 2 >= FB_PATH_MAX || dst_len + len + 2 >= FB_PATH_MAX)
		{
			res = FR_INVALID_NAME;
			break;
		}

		s_printf(src + src_len, "/%s", fno.fname);
		s_printf(dst + dst_len, "/%s", fno.fname);
		res = (fno.fattrib & AM_DIR) ? _fb_copy_tree(src, dst) : _fb_copy(src, dst);
		src[src_len] = 0;
		dst[dst_len] = 0;
		if (res)
			break;
	}
	f_closedir(&dir);

	return res;
}

static lv_obj_t *_fb_busy(const char *text)
{
	lv_obj_t *toast = nyx_toast(text);
	lv_anim_delete(toast, NULL);
	lv_obj_set_style_opa(toast, LV_OPA_COVER, 0);
	lv_refr_now(NULL);

	return toast;
}

static lv_result_t _fb_delete_all_confirm(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);
	if (btn_idx)
		return LV_RESULT_INVALID;

	lv_obj_t *busy = _fb_busy("Deleting...");

	char *path = malloc(FB_PATH_MAX);
	_fb_sel_path(path);

	int res = FR_NOT_READY;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		res = _fb_delete_tree(path);
		_sd_end(mounted_here);
	}
	free(path);
	lv_obj_delete(busy);

	nyx_toast(res ? "Failed to delete" : "Deleted");
	_fb_refresh();

	return LV_RESULT_INVALID;
}

static lv_result_t _fb_delete_confirm(lv_obj_t *mbox, u32 btn_idx)
{
	static const char * const del_all_btns[] = { "Delete All", "Cancel", "" };

	nyx_mbox_close(mbox);
	if (btn_idx)
		return LV_RESULT_INVALID;

	char *path = malloc(FB_PATH_MAX);
	_fb_sel_path(path);

	int res = FR_NOT_READY;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		f_chmod(path, 0, AM_RDO);
		res = f_unlink(path);
		_sd_end(mounted_here);
	}
	free(path);

	if (res == FR_DENIED && fb.items[fb.sel].dir)
	{
		char *text = malloc(FB_PATH_MAX);
		s_printf(text, "%s is not empty.\nDelete it and everything in it?", fb.items[fb.sel].name);
		lv_obj_t *box = nyx_mbox_create(NULL, del_all_btns, _fb_delete_all_confirm, LV_HOR_RES * 2 / 3);
		lv_obj_t *label = lv_msgbox_add_text(box, text);
		lv_label_set_recolor(label, false);
		free(text);
	}
	else if (res)
		nyx_toast("Failed to delete");
	else
		_fb_refresh();

	return LV_RESULT_INVALID;
}

static void _fb_update_paste()
{
	if (fb.paste_btn)
		lv_obj_set_hidden(fb.paste_btn, !fb.clip[0]);
}

static lv_result_t _fb_paste_confirm(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);

	if (btn_idx == 1)
	{
		fb.clip[0] = 0;
		_fb_update_paste();
	}
	if (btn_idx)
		return LV_RESULT_INVALID;

	const char *name = strrchr(fb.clip, '/');
	name = name ? name + 1 : fb.clip;

	u32 clip_len = strlen(fb.clip);
	if (fb.clip_dir && !strncmp(fb.path, fb.clip, clip_len) && (!fb.path[clip_len] || fb.path[clip_len] == '/'))
	{
		nyx_toast("Can't paste a folder into itself");
		return LV_RESULT_INVALID;
	}

	char *src = malloc(FB_PATH_MAX);
	char *dst = malloc(FB_PATH_MAX);
	strcpy(src, fb.clip);
	_path_join(dst, fb.path, name);

	int res = FR_NOT_READY;
	bool exists = false;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		exists = !f_stat(dst, NULL);
		if (!exists)
		{
			if (fb.clip_move)
				res = f_rename(src, dst);
			else
			{
				lv_obj_t *busy = _fb_busy("Copying...");
				res = fb.clip_dir ? _fb_copy_tree(src, dst) : _fb_copy(src, dst);
				lv_obj_delete(busy);
			}
		}
		_sd_end(mounted_here);
	}
	free(src);
	free(dst);

	if (exists)
		nyx_toast("That name is taken here");
	else if (res)
		nyx_toast(fb.clip_move ? "Failed to move" : "Failed to copy");
	else
	{
		nyx_toast(fb.clip_move ? "Moved" : "Copied");
		fb.clip[0] = 0;
		_fb_update_paste();
		_fb_refresh();
	}

	return LV_RESULT_INVALID;
}

static lv_result_t _fb_paste_action(lv_obj_t *btn)
{
	static const char * const copy_btns[] = { "Copy", "Forget", "Cancel", "" };
	static const char * const move_btns[] = { "Move", "Forget", "Cancel", "" };

	if (!fb.clip[0])
		return LV_RESULT_OK;

	const char *name = strrchr(fb.clip, '/');
	name = name ? name + 1 : fb.clip;

	char *text = malloc(FB_PATH_MAX * 2 + 32);
	s_printf(text, "%s %s to sd:/%s?", fb.clip_move ? "Move" : "Copy", name, fb.path);
	lv_obj_t *box = nyx_mbox_create(NULL, fb.clip_move ? move_btns : copy_btns, _fb_paste_confirm, LV_HOR_RES * 2 / 3);
	lv_obj_t *label = lv_msgbox_add_text(box, text);
	lv_label_set_recolor(label, false);
	free(text);

	return LV_RESULT_OK;
}

lv_result_t nyx_view_image_close(lv_obj_t *btn)
{
	free(fb.image);
	fb.image = NULL;

	return nyx_win_close_action(btn);
}

void nyx_view_image(const char *path, const char *btn_text, nyx_action_t action)
{
	lv_image_dsc_t *img = NULL;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		img = bmp_to_lvimg_obj(path);
		_sd_end(mounted_here);
	}

	if (!img)
	{
		nyx_toast("Only 32-bit BMP images can be shown");
		return;
	}

	char *title = malloc(FB_PATH_MAX + 64);
	s_printf(title, SYMBOL_CAMERA" %s (%dx%d)", strrchr(path, '/') ? strrchr(path, '/') + 1 : path,
		img->header.w, img->header.h);
	lv_obj_t *win = nyx_create_standard_window(title, nyx_view_image_close);
	free(title);
	if (btn_text)
		nyx_btn_set_primary(nyx_win_add_btn(win, btn_text, action));

	free(fb.image);
	fb.image = img;

	lv_obj_set_scrollable(win, false);
	lv_obj_update_layout(win);
	s32 max_w = lv_obj_get_content_width(win);
	s32 max_h = lv_obj_get_content_height(win);

	u32 scale = LV_SCALE_NONE;
	if (img->header.w > max_w)
		scale = MIN(scale, (u32)max_w * LV_SCALE_NONE / img->header.w);
	if (img->header.h > max_h)
		scale = MIN(scale, (u32)max_h * LV_SCALE_NONE / img->header.h);

	lv_obj_t *image = lv_image_create(win);
	lv_image_set_src(image, img);
	lv_image_set_scale(image, scale);
	lv_obj_set_size(image, img->header.w * scale / LV_SCALE_NONE, img->header.h * scale / LV_SCALE_NONE);
	lv_image_set_inner_align(image, LV_IMAGE_ALIGN_CENTER);
	lv_obj_center(image);
}

static lv_result_t _fb_prompt_action(lv_obj_t *mbox, u32 btn_idx)
{
	if (btn_idx)
	{
		nyx_mbox_close(mbox);
		return LV_RESULT_INVALID;
	}

	const char *name = lv_textarea_get_text(fb.prompt_ta);
	if (!name[0] || strchr(name, '/') || strchr(name, '\n'))
	{
		nyx_toast("Enter a valid name");
		return LV_RESULT_OK;
	}

	char *dst = malloc(FB_PATH_MAX);
	char *src = malloc(FB_PATH_MAX);
	_path_join(dst, fb.path, name);

	int res = FR_NOT_READY;
	bool mounted_here;
	if (_sd_begin(&mounted_here))
	{
		if (fb.prompt_mkdir)
			res = f_mkdir(dst);
		else
		{
			_fb_sel_path(src);
			res = f_rename(src, dst);
		}
		_sd_end(mounted_here);
	}
	free(src);
	free(dst);

	if (res == FR_EXIST)
	{
		nyx_toast("That name is taken");
		return LV_RESULT_OK;
	}

	nyx_mbox_close(mbox);

	if (res)
		nyx_toast(fb.prompt_mkdir ? "Failed to create the folder" : "Failed to rename");
	else
		_fb_refresh();

	return LV_RESULT_INVALID;
}

static void _fb_prompt(bool mkdir)
{
	static const char * const rename_btns[] = { "Rename", "Cancel", "" };
	static const char * const mkdir_btns[]  = { "Create", "Cancel", "" };

	fb.prompt_mkdir = mkdir;

	lv_obj_t *mbox = nyx_mbox_create(mkdir ? "Folder name" : "New name", mkdir ? mkdir_btns : rename_btns,
		_fb_prompt_action, LV_HOR_RES * 9 / 10);
	lv_obj_t *content = nyx_mbox_get_content(mbox);

	fb.prompt_ta = lv_textarea_create(content);
	lv_textarea_set_one_line(fb.prompt_ta, true);
	lv_obj_set_width(fb.prompt_ta, LV_PCT(100));
	if (!mkdir)
	{
		lv_textarea_set_text(fb.prompt_ta, fb.items[fb.sel].name);
		lv_textarea_set_cursor_pos(fb.prompt_ta, LV_TEXTAREA_CURSOR_LAST);
	}

	nyx_keyboard_create(content, fb.prompt_ta);
}

static lv_result_t _fb_op_action(lv_obj_t *mbox, u32 btn_idx)
{
	static const char * const del_btns[] = { "Delete", "Cancel", "" };

	u32 op = fb.ops[btn_idx];
	nyx_mbox_close(mbox);

	fb_item_t *item = &fb.items[fb.sel];
	char *path = malloc(FB_PATH_MAX);
	_fb_sel_path(path);

	switch (op)
	{
	case FB_OP_OPEN:
		if (_is_bmp_name(item->name))
			nyx_view_image(path, NULL, NULL);
		else
			nyx_edit_file(path);
		break;

	case FB_OP_COPY:
	case FB_OP_MOVE:
		strcpy(fb.clip, path);
		fb.clip_move = op == FB_OP_MOVE;
		fb.clip_dir  = item->dir;
		_fb_update_paste();
		nyx_toast("Open the destination and tap Paste");
		break;

	case FB_OP_RENAME:
		_fb_prompt(false);
		break;

	case FB_OP_DELETE:
	{
		char *text = malloc(FB_PATH_MAX);
		s_printf(text, "Delete %s?", item->name);
		lv_obj_t *box = nyx_mbox_create(NULL, del_btns, _fb_delete_confirm, LV_HOR_RES / 2);
		lv_obj_t *label = lv_msgbox_add_text(box, text);
		lv_label_set_recolor(label, false);
		free(text);
		break;
	}

	case FB_OP_RESTORE:
	{
		char *dst = malloc(FB_PATH_MAX);
		strcpy(dst, path);
		dst[strlen(dst) - 4] = 0;

		int res = 1;
		bool mounted_here;
		if (_sd_begin(&mounted_here))
		{
			res = _fb_copy(path, dst);
			_sd_end(mounted_here);
		}
		free(dst);

		nyx_toast(res ? "Failed to restore" : "Restored");
		if (!res)
			_fb_refresh();
		break;
	}
	}

	free(path);

	return LV_RESULT_INVALID;
}

static void _fb_actions(u32 idx)
{
	fb.sel = idx;
	fb_item_t *item = &fb.items[idx];

	const char *btns[9];
	u32 n = 0;

	if (!item->dir)
	{
		btns[n] = "Open";
		fb.ops[n++] = FB_OP_OPEN;
	}
	btns[n] = "Rename";
	fb.ops[n++] = FB_OP_RENAME;
	btns[n] = "Copy";
	fb.ops[n++] = FB_OP_COPY;
	btns[n] = "Move";
	fb.ops[n++] = FB_OP_MOVE;
	btns[n] = "Delete";
	fb.ops[n++] = FB_OP_DELETE;

	u32 len = strlen(item->name);
	if (!item->dir && len > 4 && !strcasecmp(item->name + len - 4, ".bak"))
	{
		btns[n] = "Restore";
		fb.ops[n++] = FB_OP_RESTORE;
	}
	btns[n] = "Close";
	fb.ops[n++] = FB_OP_CLOSE;
	btns[n] = "";

	char *text = malloc(FB_PATH_MAX);
	char size[32];
	_size_text(size, item->size);
	if (item->dir)
		strcpy(text, item->name);
	else
		s_printf(text, "%s\n%s", item->name, size);

	lv_obj_t *mbox = nyx_mbox_create(NULL, btns, _fb_op_action, n > 5 ? LV_HOR_RES * 19 / 20 : LV_HOR_RES * 5 / 6);
	lv_obj_t *label = lv_msgbox_add_text(mbox, text);
	lv_label_set_recolor(label, false);
	free(text);
}

static lv_result_t _fb_item_action(lv_obj_t *btn)
{
	u32 idx = nyx_obj_get_idx(btn);
	if (idx >= fb.count)
		return LV_RESULT_OK;

	fb_item_t *item = &fb.items[idx];
	if (!item->dir)
	{
		_fb_actions(idx);
		return LV_RESULT_OK;
	}

	if (strlen(fb.path) + strlen(item->name) + 2 >= FB_PATH_MAX)
		return LV_RESULT_OK;

	if (fb.path[0])
		strcat(fb.path, "/");
	strcat(fb.path, item->name);
	_fb_refresh();

	return LV_RESULT_INVALID;
}

static lv_result_t _fb_dir_edit_action(lv_obj_t *btn)
{
	u32 idx = nyx_obj_get_idx(btn);
	if (idx < fb.count)
		_fb_actions(idx);

	return LV_RESULT_OK;
}

static lv_result_t _fb_up_action(lv_obj_t *btn)
{
	if (!fb.path[0])
		return LV_RESULT_OK;

	char *slash = strrchr(fb.path, '/');
	if (slash)
		*slash = 0;
	else
		fb.path[0] = 0;
	_fb_refresh();

	return LV_RESULT_OK;
}

static lv_result_t _fb_mkdir_action(lv_obj_t *btn)
{
	_fb_prompt(true);

	return LV_RESULT_OK;
}

static lv_result_t _fb_close_action(lv_obj_t *btn)
{
	_fb_free();
	fb.win  = NULL;
	fb.list = NULL;
	fb.paste_btn = NULL;

	return nyx_win_close_action(btn);
}

lv_result_t create_window_file_browser(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_DIRECTORY" sd:/", _fb_close_action);
	nyx_win_add_btn_left(win, SYMBOL_UP" Up", _fb_up_action);
	fb.paste_btn = nyx_win_add_btn(win, SYMBOL_COPY" Paste", _fb_paste_action);
	nyx_win_add_btn(win, SYMBOL_DIRECTORY" New Folder", _fb_mkdir_action);

	fb.win = win;

	fb.list = nyx_list_create(win);
	lv_obj_set_size(fb.list, LV_PCT(100), LV_PCT(100));
	_fb_update_paste();

	_fb_refresh();

	return LV_RESULT_OK;
}

bool nyx_bmp_size(const char *path, u32 *w, u32 *h)
{
	FIL fp;
	u8 hdr[30];
	UINT rd = 0;

	if (f_open(&fp, path, FA_READ))
		return false;
	f_read(&fp, hdr, sizeof(hdr), &rd);
	f_close(&fp);

	if (rd != sizeof(hdr) || hdr[0] != 'B' || hdr[1] != 'M' || hdr[28] != 32)
		return false;

	*w = hdr[18] | hdr[19] << 8 | hdr[20] << 16 | hdr[21] << 24;
	s32 sh = hdr[22] | hdr[23] << 8 | hdr[24] << 16 | hdr[25] << 24;
	*h = sh < 0 ? -sh : sh;

	return true;
}
