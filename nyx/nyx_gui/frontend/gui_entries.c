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
#include "gui_entries.h"
#include "gui_files.h"

#define ENTRIES_PATH "bootloader/enodia/entries.txt"
#define ENTRIES_MAX  256

static nyx_entries_t win_entries;
static lv_obj_t *win_list;
static lv_obj_t *entries_win;

static u32 _entries_add(nyx_entry_t *ents, u32 count, link_t *secs, bool more)
{
	u32 idx = 1;

	LIST_FOREACH_ENTRY(ini_sec_t, sec, secs, link)
	{
		if (!strcmp(sec->name, "config") || sec->type != INI_CHOICE)
			continue;

		if (count < ENTRIES_MAX)
		{
			ents[count].sec   = sec;
			ents[count].idx   = idx;
			ents[count].more  = more;
			ents[count].shown = true;
			count++;
		}
		idx++;
	}

	return count;
}

u32 nyx_entries_load(nyx_entries_t *e, bool main_cfg, bool more_cfg)
{
	list_init(&e->main);
	list_init(&e->more);
	e->count = 0;
	e->ents  = NULL;

	if (main_cfg && ini_parse(&e->main, "bootloader/hekate_ipl.ini", false))
		list_init(&e->main);
	if (more_cfg && ini_parse(&e->more, "bootloader/ini", true))
		list_init(&e->more);

	nyx_entry_t *found = zalloc(sizeof(nyx_entry_t) * ENTRIES_MAX);
	u32 count = _entries_add(found, 0, &e->main, false);
	count = _entries_add(found, count, &e->more, true);

	e->ents = zalloc(sizeof(nyx_entry_t) * ENTRIES_MAX);

	u32 size = 0;
	char *order = sd_file_read(ENTRIES_PATH, &size);
	bool *used = zalloc(ENTRIES_MAX);

	for (char *line = order; order && line < order + size;)
	{
		char *end = line;
		while (end < order + size && *end != '\n' && *end != '\r')
			end++;
		*end = 0;

		if (line[0] == '+' || line[0] == '-')
		{
			for (u32 i = 0; i < count; i++)
			{
				if (used[i] || strcmp(found[i].sec->name, line + 1))
					continue;

				used[i] = true;
				e->ents[e->count] = found[i];
				e->ents[e->count].shown = line[0] == '+';
				e->count++;
				break;
			}
		}

		line = end + 1;
	}

	for (u32 i = 0; i < count; i++)
		if (!used[i])
			e->ents[e->count++] = found[i];

	free(used);
	free(order);
	free(found);

	return e->count;
}

void nyx_entries_free(nyx_entries_t *e)
{
	ini_free(&e->main);
	ini_free(&e->more);
	free(e->ents);
	e->ents  = NULL;
	e->count = 0;
}

static lv_obj_t *_row_switch(lv_obj_t *row)
{
	return lv_obj_get_child(row, -1);
}

static lv_result_t _move_row(lv_obj_t *btn, s32 dir)
{
	lv_obj_t *row = lv_obj_get_parent(btn);
	s32 idx = lv_obj_get_index(row) + dir;

	if (idx >= 0 && idx < (s32)lv_obj_get_child_count(win_list))
	{
		lv_obj_move_to_index(row, idx);
		lv_obj_scroll_to_view(row, nyx_reduce_motion ? LV_ANIM_OFF : LV_ANIM_ON);
	}

	return LV_RESULT_OK;
}

static lv_result_t _row_up_action(lv_obj_t *btn)
{
	return _move_row(btn, -1);
}

static lv_result_t _row_down_action(lv_obj_t *btn)
{
	return _move_row(btn, 1);
}

static lv_result_t _entries_save_action(lv_obj_t *btn)
{
	char *buf = zalloc(SZ_64K);
	u32 len = 0;

	for (u32 i = 0; i < lv_obj_get_child_count(win_list); i++)
	{
		lv_obj_t *row = lv_obj_get_child(win_list, i);
		nyx_entry_t *ent = &win_entries.ents[nyx_obj_get_idx(row)];
		const char *name = ent->sec->name;

		if (len + strlen(name) + 3 > SZ_64K)
			break;

		buf[len++] = lv_obj_has_state(_row_switch(row), LV_STATE_CHECKED) ? '+' : '-';
		strcpy(buf + len, name);
		len += strlen(name);
		buf[len++] = '\n';
	}

	bool mounted = sd_get_card_mounted();
	int res = mounted ? 0 : sd_mount();
	if (!res)
	{
		f_mkdir("bootloader/enodia");
		res = sd_save_to_file(buf, len, ENTRIES_PATH);
	}
	if (!mounted)
		sd_unmount();

	free(buf);

	nyx_toast(res ? "Failed to save" : "Saved");

	return LV_RESULT_OK;
}

static lv_result_t _entries_close_action(lv_obj_t *btn)
{
	nyx_entries_free(&win_entries);
	win_list = NULL;
	entries_win = NULL;

	return nyx_win_close_action(btn);
}

static lv_obj_t *_small_btn(lv_obj_t *parent, const char *text, nyx_action_t action)
{
	lv_obj_t *btn = nyx_btn_create(parent, text, action);
	lv_obj_set_size(btn, LV_DPI * 9 / 10, LV_DPI / 2);
	lv_obj_set_style_pad_all(btn, 0, 0);
	lv_obj_center(nyx_btn_get_label(btn));

	return btn;
}

#define ED_PATH_MAX 128
#define ED_PICK_MAX 64
#define ED_NAME_MAX 64
#define ED_FILE_MAX SZ_64K

enum
{
	ED_PAYLOAD,
	ED_CFW,
	ED_CFW_SYS,
	ED_CFW_EMU,
	ED_STOCK,
	ED_OTHER
};

static const char * const ed_keys[] = {
	"payload", "pkg3", "fss0", "stock", "emummcforce", "emummc_force_disable", "icon", "logopath", NULL
};

static struct
{
	ini_sec_t *sec;
	bool more;
	bool other;
	char name[ED_NAME_MAX];
	char pkg3[ED_PATH_MAX];
	char icon[ED_PATH_MAX];
	char logo[ED_PATH_MAX];
	char pick[ED_PATH_MAX];
	bool pick_logo;
	char *payloads;
	u32 payload_count;
	char *picks;
	u32 pick_count;
	lv_obj_t *win;
	lv_obj_t *picker;
	lv_obj_t *name_btn;
	lv_obj_t *name_ta;
	lv_obj_t *type_dd;
	lv_obj_t *payload_row;
	lv_obj_t *payload_dd;
	lv_obj_t *icon_btn;
	lv_obj_t *logo_btn;
} ed;

static bool _ed_managed(const char *key, bool other)
{
	for (u32 i = other ? 6 : 0; ed_keys[i]; i++)
		if (!strcmp(key, ed_keys[i]))
			return true;

	return false;
}

static const char *_ed_val(const char *key)
{
	if (!ed.sec)
		return NULL;

	LIST_FOREACH_ENTRY(ini_kv_t, kv, &ed.sec->kvs, link)
		if (!strcmp(kv->key, key))
			return kv->val;

	return NULL;
}

static u32 _ed_detect(void)
{
	if (!ed.sec)
		return ED_CFW;
	if (_ed_val("payload"))
		return ED_PAYLOAD;

	const char *pkg3 = _ed_val("pkg3") ? _ed_val("pkg3") : _ed_val("fss0");
	if (!pkg3)
		return ED_OTHER;

	strcpy(ed.pkg3, pkg3);

	const char *stock = _ed_val("stock");
	const char *emu   = _ed_val("emummcforce");
	const char *sys   = _ed_val("emummc_force_disable");
	if (stock && stock[0] == '1')
		return ED_STOCK;
	if (emu && emu[0] == '1')
		return ED_CFW_EMU;
	if (sys && sys[0] == '1')
		return ED_CFW_SYS;

	return ED_CFW;
}

static const char *_ed_file_name(const char *path)
{
	if (!path[0])
		return "None";

	const char *slash = strrchr(path, '/');

	return slash ? slash + 1 : path;
}

static void _ed_refresh(void)
{
	lv_label_set_text(nyx_btn_get_label(ed.name_btn), ed.name[0] ? ed.name : "Tap to name");
	lv_label_set_text(nyx_btn_get_label(ed.icon_btn), _ed_file_name(ed.icon));
	lv_label_set_text(nyx_btn_get_label(ed.logo_btn), _ed_file_name(ed.logo));

	if (lv_dropdown_get_selected(ed.type_dd) == ED_PAYLOAD)
		lv_obj_set_hidden(ed.payload_row, false);
	else
		lv_obj_set_hidden(ed.payload_row, true);
}

static lv_result_t _ed_type_action(lv_obj_t *dd)
{
	_ed_refresh();

	return LV_RESULT_OK;
}

static lv_result_t _ed_name_action(lv_obj_t *mbox, u32 btn_idx)
{
	if (!btn_idx)
	{
		const char *name = lv_textarea_get_text(ed.name_ta);
		if (!name[0] || strlen(name) >= ED_NAME_MAX || strchr(name, '[') || strchr(name, ']') || strchr(name, '\n'))
		{
			nyx_toast("Enter a valid name");
			return LV_RESULT_OK;
		}
		strcpy(ed.name, name);
		_ed_refresh();
	}

	nyx_mbox_close(mbox);

	return LV_RESULT_INVALID;
}

static lv_result_t _ed_name_prompt(lv_obj_t *btn)
{
	static const char * const btns[] = { "Done", "Cancel", "" };

	lv_obj_t *mbox = nyx_mbox_create("Entry name", btns, _ed_name_action, LV_HOR_RES * 9 / 10);
	lv_obj_t *content = nyx_mbox_get_content(mbox);

	ed.name_ta = lv_textarea_create(content);
	lv_textarea_set_one_line(ed.name_ta, true);
	lv_textarea_set_max_length(ed.name_ta, ED_NAME_MAX - 1);
	lv_obj_set_width(ed.name_ta, LV_PCT(100));
	lv_textarea_set_text(ed.name_ta, ed.name);
	lv_textarea_set_cursor_pos(ed.name_ta, LV_TEXTAREA_CURSOR_LAST);

	nyx_keyboard_create(content, ed.name_ta);

	return LV_RESULT_OK;
}

static lv_result_t _ed_picker_close(lv_obj_t *btn)
{
	free(ed.picks);
	ed.picks  = NULL;
	ed.picker = NULL;

	return nyx_win_close_action(btn);
}

static void _ed_pick_set(const char *path)
{
	strcpy(ed.pick_logo ? ed.logo : ed.icon, path);
	_ed_refresh();

	if (ed.picker)
		_ed_picker_close(ed.picker);
}

static lv_result_t _ed_pick_use(lv_obj_t *btn)
{
	nyx_view_image_close(btn);
	_ed_pick_set(ed.pick);

	return LV_RESULT_INVALID;
}

static lv_result_t _ed_pick_item(lv_obj_t *btn)
{
	u32 idx = nyx_obj_get_idx(btn);
	if (!idx)
	{
		_ed_pick_set("");
		return LV_RESULT_INVALID;
	}

	if (idx > ed.pick_count)
		return LV_RESULT_OK;

	strcpy(ed.pick, ed.picks + (idx - 1) * ED_PATH_MAX);
	nyx_view_image(ed.pick, SYMBOL_OK" Use", _ed_pick_use);

	return LV_RESULT_OK;
}

static lv_result_t _ed_picker_open(bool logo)
{
	ed.pick_logo = logo;

	lv_obj_t *win = nyx_create_standard_window(logo ? SYMBOL_CAMERA" Boot Logo" : SYMBOL_CAMERA" Icon", _ed_picker_close);
	ed.picker = win;

	lv_obj_t *list = nyx_list_create(win);
	lv_obj_set_size(list, LV_PCT(100), LV_PCT(100));

	const char *cur = logo ? ed.logo : ed.icon;
	lv_obj_t *row = nyx_list_add(list, SYMBOL_CLOSE, "None", _ed_pick_item);
	nyx_obj_set_idx(row, 0);
	if (!cur[0])
		lv_obj_set_checked(row, true);

	ed.picks = zalloc(ED_PICK_MAX * ED_PATH_MAX);
	ed.pick_count = 0;

	bool mounted = sd_get_card_mounted();
	if (mounted || !sd_mount())
	{
		DIR dir;
		FILINFO fno;
		if (!f_opendir(&dir, "bootloader/res"))
		{
			while (ed.pick_count < ED_PICK_MAX && !f_readdir(&dir, &fno) && fno.fname[0])
			{
				const char *dot = strrchr(fno.fname, '.');
				if ((fno.fattrib & AM_DIR) || !dot || strcasecmp(dot, ".bmp") || strlen(fno.fname) > 100)
					continue;

				char *path = ed.picks + ed.pick_count * ED_PATH_MAX;
				s_printf(path, "bootloader/res/%s", fno.fname);

				u32 w, h;
				if (!nyx_bmp_size(path, &w, &h))
					continue;

				ed.pick_count++;
				row = nyx_list_add(list, SYMBOL_CAMERA, fno.fname, _ed_pick_item);
				lv_label_set_recolor(lv_obj_get_child(row, -1), false);
				nyx_obj_set_idx(row, ed.pick_count);
				if (!strcmp(path, cur))
					lv_obj_set_checked(row, true);
			}
			f_closedir(&dir);
		}

		if (!mounted)
			sd_unmount();
	}

	if (!ed.pick_count)
		nyx_list_add(list, NULL, "#FFDD00 Put 32-bit BMPs in bootloader/res.#", NULL);

	return LV_RESULT_OK;
}

static lv_result_t _ed_icon_action(lv_obj_t *btn)
{
	return _ed_picker_open(false);
}

static lv_result_t _ed_logo_action(lv_obj_t *btn)
{
	return _ed_picker_open(true);
}

static void _ed_append(char *buf, u32 *len, const char *key, const char *val)
{
	if (*len + strlen(key) + strlen(val) + 3 >= ED_FILE_MAX)
		return;

	s_printf(buf + *len, "%s=%s\n", key, val);
	*len += strlen(buf + *len);
}

static u32 _ed_build(char *buf)
{
	u32 type = lv_dropdown_get_selected(ed.type_dd);
	bool other = type == ED_OTHER;
	const char *pkg3 = ed.pkg3[0] ? ed.pkg3 : "atmosphere/package3";

	s_printf(buf, "[%s]\n", ed.name);
	u32 len = strlen(buf);

	switch (type)
	{
	case ED_PAYLOAD:
		_ed_append(buf, &len, "payload", ed.payloads + lv_dropdown_get_selected(ed.payload_dd) * ED_PATH_MAX);
		break;
	case ED_CFW:
		_ed_append(buf, &len, "pkg3", pkg3);
		break;
	case ED_CFW_SYS:
		_ed_append(buf, &len, "pkg3", pkg3);
		_ed_append(buf, &len, "emummc_force_disable", "1");
		break;
	case ED_CFW_EMU:
		_ed_append(buf, &len, "pkg3", pkg3);
		_ed_append(buf, &len, "emummcforce", "1");
		break;
	case ED_STOCK:
		_ed_append(buf, &len, "pkg3", pkg3);
		_ed_append(buf, &len, "stock", "1");
		_ed_append(buf, &len, "emummc_force_disable", "1");
		break;
	}

	if (ed.sec)
	{
		LIST_FOREACH_ENTRY(ini_kv_t, kv, &ed.sec->kvs, link)
			if (!_ed_managed(kv->key, other))
				_ed_append(buf, &len, kv->key, kv->val);
	}

	if (ed.icon[0])
		_ed_append(buf, &len, "icon", ed.icon);
	if (ed.logo[0])
		_ed_append(buf, &len, "logopath", ed.logo);

	return len;
}

static bool _ed_find_sec(const char *buf, u32 size, const char *name, u32 *start, u32 *end)
{
	u32 nlen = strlen(name);
	bool found = false;

	for (u32 i = 0; i < size;)
	{
		u32 eol = i;
		while (eol < size && buf[eol] != '\n')
			eol++;
		u32 l = eol;
		if (l > i && buf[l - 1] == '\r')
			l--;

		if (found && (buf[i] == '[' || buf[i] == '{'))
		{
			*end = i;
			return true;
		}

		if (!found && buf[i] == '[' && l - i == nlen + 2 && buf[l - 1] == ']' && !memcmp(buf + i + 1, name, nlen))
		{
			*start = i;
			found = true;
		}

		i = eol + 1;
	}

	*end = size;

	return found;
}

static char *_ed_open_file(char *path, u32 *size, u32 *start, u32 *end)
{
	if (!ed.more)
	{
		strcpy(path, "bootloader/hekate_ipl.ini");
		char *buf = sd_file_read(path, size);
		if (buf && _ed_find_sec(buf, *size, ed.sec->name, start, end))
			return buf;
		free(buf);

		return NULL;
	}

	DIR dir;
	FILINFO fno;
	char *buf = NULL;
	if (f_opendir(&dir, "bootloader/ini"))
		return NULL;

	while (!f_readdir(&dir, &fno) && fno.fname[0])
	{
		const char *dot = strrchr(fno.fname, '.');
		if ((fno.fattrib & AM_DIR) || !dot || strcasecmp(dot, ".ini") || strlen(fno.fname) > 100)
			continue;

		s_printf(path, "bootloader/ini/%s", fno.fname);
		buf = sd_file_read(path, size);
		if (buf && _ed_find_sec(buf, *size, ed.sec->name, start, end))
			break;
		free(buf);
		buf = NULL;
	}
	f_closedir(&dir);

	return buf;
}

static int _ed_write(bool remove)
{
	char *path = malloc(ED_PATH_MAX);
	char *sec = zalloc(ED_FILE_MAX);
	u32 sec_len = remove ? 0 : _ed_build(sec);
	int res = 1;

	if (!ed.sec)
	{
		char slug[ED_NAME_MAX];
		u32 n = 0;
		for (const char *c = ed.name; *c && n < 40; c++)
		{
			char ch = *c;
			if (ch >= 'A' && ch <= 'Z')
				ch += 'a' - 'A';
			slug[n++] = ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) ? ch : '_';
		}
		slug[n] = 0;

		f_mkdir("bootloader/ini");
		FILINFO fno;
		s_printf(path, "bootloader/ini/%s.ini", slug);
		for (u32 i = 2; !f_stat(path, &fno) && i < 100; i++)
			s_printf(path, "bootloader/ini/%s_%d.ini", slug, i);

		res = sd_save_to_file(sec, sec_len, path);
		goto out;
	}

	u32 size, start, end;
	char *buf = _ed_open_file(path, &size, &start, &end);
	if (!buf)
		goto out;

	bool crlf = false;
	for (u32 i = 1; i < size && !crlf; i++)
		if (buf[i] == '\n' && buf[i - 1] == '\r')
			crlf = true;

	if (sec_len)
	{
		sec_len--;
		while (end > start && (buf[end - 1] == '\n' || buf[end - 1] == '\r'))
			end--;
	}

	char *out = zalloc(size + sec_len * 2 + 2);
	memcpy(out, buf, start);
	u32 len = start;
	for (u32 i = 0; i < sec_len; i++)
	{
		if (crlf && sec[i] == '\n')
			out[len++] = '\r';
		out[len++] = sec[i];
	}
	memcpy(out + len, buf + end, size - end);
	len += size - end;

	bool empty = ed.more;
	for (u32 i = 0; empty && i < len; i++)
		if (out[i] == '[')
			empty = false;
	res = empty ? f_unlink(path) : sd_save_to_file(out, len, path);

	free(out);
	free(buf);

out:
	free(sec);
	free(path);

	return res;
}

static bool _ed_name_taken(void)
{
	for (u32 i = 0; i < win_entries.count; i++)
		if (win_entries.ents[i].sec != ed.sec && !strcmp(win_entries.ents[i].sec->name, ed.name))
			return true;

	return !strcmp(ed.name, "config");
}

static lv_result_t _ed_close(lv_obj_t *btn)
{
	free(ed.payloads);
	ed.payloads = NULL;
	ed.win = NULL;

	return nyx_win_close_action(btn);
}

static void _ed_finish(int res, const char *done)
{
	if (res)
	{
		nyx_toast("Failed to save");
		return;
	}

	_ed_close(ed.win);
	if (entries_win)
		_entries_close_action(entries_win);
	create_window_boot_entries(NULL);
	nyx_toast(done);
}

static lv_result_t _ed_save_action(lv_obj_t *btn)
{
	if (!ed.name[0])
	{
		nyx_toast("Enter a name");
		return LV_RESULT_OK;
	}
	if (_ed_name_taken())
	{
		nyx_toast("That name is taken");
		return LV_RESULT_OK;
	}
	if (lv_dropdown_get_selected(ed.type_dd) == ED_PAYLOAD && !ed.payload_count)
	{
		nyx_toast("Put a payload in bootloader/payloads");
		return LV_RESULT_OK;
	}

	bool mounted = sd_get_card_mounted();
	int res = mounted ? 0 : sd_mount();
	if (!res)
		res = _ed_write(false);
	if (!mounted)
		sd_unmount();

	_ed_finish(res, "Saved");

	return LV_RESULT_INVALID;
}

static lv_result_t _ed_delete_confirm(lv_obj_t *mbox, u32 btn_idx)
{
	nyx_mbox_close(mbox);
	if (btn_idx)
		return LV_RESULT_INVALID;

	bool mounted = sd_get_card_mounted();
	int res = mounted ? 0 : sd_mount();
	if (!res)
		res = _ed_write(true);
	if (!mounted)
		sd_unmount();

	_ed_finish(res, "Deleted");

	return LV_RESULT_INVALID;
}

static lv_result_t _ed_delete_action(lv_obj_t *btn)
{
	static const char * const btns[] = { "Delete", "Cancel", "" };

	char text[ED_NAME_MAX + 16];
	s_printf(text, "Delete %s?", ed.sec->name);
	lv_obj_t *box = nyx_mbox_create(NULL, btns, _ed_delete_confirm, LV_HOR_RES / 2);
	lv_label_set_recolor(lv_msgbox_add_text(box, text), false);

	return LV_RESULT_OK;
}

static lv_obj_t *_ed_row(lv_obj_t *parent, const char *title)
{
	lv_obj_t *row = nyx_cont_create(parent);
	lv_obj_set_width(row, LV_PCT(100));
	lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
	lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
	lv_obj_set_style_pad_hor(row, LV_DPI / 4, 0);

	nyx_label_create(row, title);

	return row;
}

static lv_obj_t *_ed_row_btn(lv_obj_t *parent, const char *title, nyx_action_t action)
{
	lv_obj_t *btn = nyx_btn_create(_ed_row(parent, title), "", action);
	lv_obj_set_width(btn, LV_DPI * 4);
	lv_obj_t *label = nyx_btn_get_label(btn);
	lv_label_set_recolor(label, false);
	lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
	lv_obj_set_width(label, LV_PCT(100));

	return btn;
}

static lv_obj_t *_ed_row_dd(lv_obj_t *parent, const char *title, const char *options, u32 sel, nyx_action_t action)
{
	lv_obj_t *dd = lv_dropdown_create(_ed_row(parent, title));
	lv_dropdown_set_options(dd, options);
	lv_dropdown_set_symbol(dd, SYMBOL_DOWN);
	lv_dropdown_set_selected(dd, sel);
	lv_obj_set_width(dd, LV_DPI * 4);
	if (action)
		nyx_obj_set_change_action(dd, action);

	return dd;
}

static char *_ed_payload_options(void)
{
	ed.payloads = zalloc(ED_PICK_MAX * ED_PATH_MAX);
	ed.payload_count = 0;

	const char *cur = _ed_val("payload");
	if (cur && strlen(cur) < ED_PATH_MAX)
		strcpy(ed.payloads + ed.payload_count++ * ED_PATH_MAX, cur);

	DIR dir;
	FILINFO fno;
	if (!f_opendir(&dir, "bootloader/payloads"))
	{
		while (ed.payload_count < ED_PICK_MAX && !f_readdir(&dir, &fno) && fno.fname[0])
		{
			const char *dot = strrchr(fno.fname, '.');
			if ((fno.fattrib & AM_DIR) || !dot || strcasecmp(dot, ".bin") || strlen(fno.fname) > 100)
				continue;

			char *path = ed.payloads + ed.payload_count * ED_PATH_MAX;
			s_printf(path, "bootloader/payloads/%s", fno.fname);
			if (cur && !strcmp(path, cur))
				continue;
			ed.payload_count++;
		}
		f_closedir(&dir);
	}

	char *opts = zalloc(ED_PICK_MAX * (ED_PATH_MAX + 1) + 64);
	u32 len = 0;
	for (u32 i = 0; i < ed.payload_count; i++)
	{
		const char *name = _ed_file_name(ed.payloads + i * ED_PATH_MAX);
		if (i)
			opts[len++] = '\n';
		strcpy(opts + len, name);
		len += strlen(name);
	}
	if (!ed.payload_count)
		strcpy(opts, "None found");

	return opts;
}

static lv_result_t _ed_open(nyx_entry_t *ent)
{
	memset(&ed, 0, sizeof(ed));
	ed.sec  = ent ? ent->sec : NULL;
	ed.more = ent ? ent->more : true;

	if (ed.sec)
	{
		strncpy(ed.name, ed.sec->name, ED_NAME_MAX - 1);
		const char *icon = _ed_val("icon");
		const char *logo = _ed_val("logopath");
		if (icon && strlen(icon) < ED_PATH_MAX)
			strcpy(ed.icon, icon);
		if (logo && strlen(logo) < ED_PATH_MAX)
			strcpy(ed.logo, logo);
	}

	u32 type = _ed_detect();

	bool mounted = sd_get_card_mounted();
	if (!mounted && sd_mount())
	{
		nyx_toast("Failed to mount the SD card");
		return LV_RESULT_OK;
	}
	char *payload_opts = _ed_payload_options();
	if (!mounted)
		sd_unmount();

	lv_obj_t *win = nyx_create_standard_window(ed.sec ? SYMBOL_EDIT" Edit Entry" : SYMBOL_FILE" New Entry", _ed_close);
	ed.win = win;
	nyx_btn_set_primary(nyx_win_add_btn(win, SYMBOL_SAVE" Save", _ed_save_action));
	if (ed.sec)
		nyx_win_add_btn_left(win, SYMBOL_TRASH" Delete", _ed_delete_action);

	lv_obj_t *col = nyx_cont_create(win);
	lv_obj_set_size(col, LV_PCT(100), LV_SIZE_CONTENT);
	lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(col, LV_DPI / 6, 0);

	ed.name_btn = _ed_row_btn(col, SYMBOL_EDIT" Name", _ed_name_prompt);
	ed.type_dd  = _ed_row_dd(col, SYMBOL_SETTINGS" Boots",
		type == ED_OTHER ?
			"Payload\nAtmosphère\nAtmosphère on sysMMC\nAtmosphère on emuMMC\nStock\nKeep current" :
			"Payload\nAtmosphère\nAtmosphère on sysMMC\nAtmosphère on emuMMC\nStock",
		type, _ed_type_action);

	ed.payload_dd  = _ed_row_dd(col, SYMBOL_FILE_ARC" Payload", payload_opts, 0, NULL);
	ed.payload_row = lv_obj_get_parent(ed.payload_dd);
	free(payload_opts);

	ed.icon_btn = _ed_row_btn(col, SYMBOL_CAMERA" Icon", _ed_icon_action);
	ed.logo_btn = _ed_row_btn(col, SYMBOL_CAMERA" Boot Logo", _ed_logo_action);

	if (ed.sec)
	{
		lv_obj_t *hint = nyx_label_create(col, "Other settings in this entry are kept.");
		lv_obj_add_style(hint, &nyx_st.hint, 0);
		lv_obj_set_style_pad_left(hint, LV_DPI / 4, 0);
	}

	_ed_refresh();

	return LV_RESULT_OK;
}

static lv_result_t _row_edit_action(lv_obj_t *btn)
{
	return _ed_open(&win_entries.ents[nyx_obj_get_idx(lv_obj_get_parent(btn))]);
}

static lv_result_t _entries_new_action(lv_obj_t *btn)
{
	return _ed_open(NULL);
}

lv_result_t create_window_boot_entries(lv_obj_t *btn)
{
	lv_obj_t *win = nyx_create_standard_window(SYMBOL_LIST" Boot Entries", _entries_close_action);
	entries_win = win;
	nyx_win_add_btn(win, SYMBOL_SAVE" Save", _entries_save_action);
	nyx_win_add_btn_left(win, SYMBOL_FILE" New", _entries_new_action);

	bool mounted = sd_get_card_mounted();
	if (!mounted && sd_mount())
	{
		nyx_label_create(win, "#FFDD00 Failed to mount the SD card.#");
		return LV_RESULT_OK;
	}

	nyx_entries_load(&win_entries, true, true);

	if (!mounted)
		sd_unmount();

	if (!win_entries.count)
	{
		nyx_label_create(win,
			"#FFDD00 No boot entries found.#\n"
			"Add entries to #96FF00 bootloader/hekate_ipl.ini# or #96FF00 bootloader/ini/#.");
		return LV_RESULT_OK;
	}

	win_list = lv_obj_create(win);
	lv_obj_set_size(win_list, LV_PCT(100), LV_PCT(100));
	lv_obj_set_flex_flow(win_list, LV_FLEX_FLOW_COLUMN);
	lv_obj_set_style_pad_row(win_list, LV_DPI / 10, 0);
	lv_obj_set_style_pad_hor(win_list, LV_DPI / 5, 0);

	for (u32 i = 0; i < win_entries.count; i++)
	{
		nyx_entry_t *ent = &win_entries.ents[i];

		lv_obj_t *row = nyx_cont_create(win_list);
		lv_obj_set_width(row, LV_PCT(100));
		lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
		lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
		lv_obj_set_style_pad_column(row, LV_DPI / 5, 0);
		nyx_obj_set_idx(row, i);

		lv_obj_t *name = nyx_label_create(row, NULL);
		lv_label_set_recolor(name, false);
		lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
		lv_label_set_text(name, ent->sec->name);
		lv_obj_set_flex_grow(name, 1);

		lv_obj_t *src = nyx_label_create(row, ent->more ? "ini folder" : "hekate_ipl.ini");
		lv_obj_add_style(src, &nyx_st.hint, 0);

		_small_btn(row, SYMBOL_EDIT, _row_edit_action);
		_small_btn(row, SYMBOL_UP, _row_up_action);
		_small_btn(row, SYMBOL_DOWN, _row_down_action);

		lv_obj_t *sw = lv_switch_create(row);
		lv_obj_set_size(sw, 56, 30);
		if (ent->shown)
			lv_obj_add_state(sw, LV_STATE_CHECKED);
	}

	return LV_RESULT_OK;
}
