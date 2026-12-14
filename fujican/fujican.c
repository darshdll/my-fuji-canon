/* Fuji-Canon (fujican): shoot your Canon in rolls, with Fujifilm's looks.
 *
 * Load a roll (one of Fujifilm's film simulations and 36, 24 or 12 frames)
 * from Magic Lantern's Shoot menu. Loading it sets Canon's picture style and
 * white balance for that look, so the JPEGs Canon saves already have it:
 * they are ready to copy off the card. ISO stays whatever you set.
 *
 * Every photo is also written to FUJICAN.CSV at the top of the card, so
 * you can check which look it was taken with:
 *
 *   roll,frame,film,jpeg,raw,folder,taken
 *   3,12,classicchrome,IMG_0123.JPG,IMG_0123.CR2,100CANON,2026-12-13 14:03:22
 *
 * When the roll is full the camera beeps twice and asks for a new roll.
 * Photos taken with no roll loaded are logged with the film "none".
 *
 * The JPEG's look comes from Canon's own picture engine, the way a Fujifilm
 * "recipe" does: contrast, saturation, colour tone, sharpness and white
 * balance. Grain, halation and colour tables need a darkroom of our own,
 * which is a later step. Keep shooting RAW+JPEG so the RAWs are there for it.
 *
 * Copyright (C) 2026 <your name>
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See LICENSE.
 */

#include <module.h>
#include <dryos.h>
#include <menu.h>
#include <config.h>
#include <fio-ml.h>
#include <fileprefix.h>
#include <property.h>
#include <propvalues.h>
#include <lens.h>
#include <picstyle.h>
#include <beep.h>
#include <notify_box.h>

extern int ml_started;          /* Magic Lantern sets this once it has finished starting */

#define LOG_PATH "FUJICAN.CSV"  /* at the top of the card */

/* ------------------------------------------------------------ the films */

/* Canon's picture styles, as the camera numbers them */
#define PS_STANDARD   0x81
#define PS_PORTRAIT   0x82
#define PS_LANDSCAPE  0x83
#define PS_NEUTRAL    0x84
#define PS_MONO       0x86

#define PS_USER1      0x21      /* "User Def. 1": you set it up in Canon's menu (see Sepia below) */

struct film
{
    const char *name;           /* shown in the menu */
    const char *key;            /* written to the CSV */
    int picstyle;
    int contrast;               /* -4 .. 4 */
    int sharpness;              /*  0 .. 7 */
    int saturation;             /* -4 .. 4 (not used in Monochrome) */
    int color_tone;             /* -4 .. 4: minus = redder skin, plus = yellower (not used in Monochrome) */
    int kelvin;                 /* white balance: 5500 = daylight film, 3200 = tungsten film */
    int wb_gm;                  /* white balance shift: + green, - magenta (-9 .. 9) */
    int wb_ba;                  /* white balance shift: + amber, - blue    (-9 .. 9) */
};

/* Fujifilm's film simulations. Starting points made up by eye from each
 * look's description, not measured from a Fujifilm camera (how Fujifilm
 * makes them isn't public). Change the numbers, shoot, compare, and change
 * them again. */
static const struct film films[] =
{
    /* name               key             style         con sha sat tone  kelvin  gm  ba */
    { "Provia",           "provia",        PS_STANDARD,   0,  3,  0,  0,   5500,   0,  0 },
    { "Velvia",           "velvia",        PS_LANDSCAPE,  2,  3,  3,  0,   5500,  -1,  0 },
    { "Astia",            "astia",         PS_STANDARD,  -1,  3,  1,  1,   5500,   0,  0 },
    { "Classic Chrome",   "classicchrome", PS_NEUTRAL,    1,  2, -2,  0,   5500,  -1,  0 },
    { "Reala Ace",        "realaace",      PS_STANDARD,   1,  3,  1,  0,   5500,   0,  0 },
    { "PRO Neg. Hi",      "proneghi",      PS_PORTRAIT,   1,  2,  0,  0,   5500,   0,  0 },
    { "PRO Neg. Std",     "pronegstd",     PS_PORTRAIT,  -1,  2, -1,  0,   5500,   0,  0 },
    { "Classic Neg.",     "classicneg",    PS_STANDARD,   2,  3, -1, -1,   5500,   2, -1 },
    { "Nostalgic Neg.",   "nostalgicneg",  PS_STANDARD,   1,  2,  0,  1,   5500,   0,  4 },
    { "Eterna",           "eterna",        PS_NEUTRAL,   -3,  1, -3,  0,   5500,   1, -1 },
    { "Eterna Bleach BP", "eternabb",      PS_NEUTRAL,    3,  2, -4,  0,   5500,   0,  0 },
    { "Acros",            "acros",         PS_MONO,       2,  4,  0,  0,   5500,   0,  0 },
    { "Monochrome",       "monochrome",    PS_MONO,       0,  3,  0,  0,   5500,   0,  0 },
    /* Sepia: in Canon's menu set Picture Style > User Def. 1 > Detail set to
     * Monochrome with Toning effect: Sepia, once. ML can't set toning itself. */
    { "Sepia",            "sepia",         PS_USER1,      0,  3,  0,  0,   5500,   0,  0 },
};
#define NFILMS COUNT(films)

static const char *film_names[NFILMS];   /* filled in from films[] at start-up, for the menu */

static const char *length_names[] = { "36", "24", "12" };
static const int   lengths[]      = {  36,   24,   12  };

/* ------------------------------------------------------------ settings */

/* Saved on the card (ML/SETTINGS/FUJICAN.CFG), so a roll carries on after
 * the camera is switched off. (If the battery is pulled while it is on,
 * Magic Lantern may not get to save them.) */
static CONFIG_INT("fujican.film",    film_sel,     0);  /* the film chosen for the next roll */
static CONFIG_INT("fujican.length",  length_sel,   0);  /* index into lengths[] */
static CONFIG_INT("fujican.loaded",  roll_loaded,  0);
static CONFIG_INT("fujican.roll",    roll_number,  0);
static CONFIG_INT("fujican.rollfilm", roll_film,   0);  /* the film in the camera now */
static CONFIG_INT("fujican.rolllen", roll_length, 36);
static CONFIG_INT("fujican.shot",    frames_shot,  0);

/* ------------------------------------------------------------ state */

static int last_file    = -1;   /* Canon's number of the last photo we have seen */
static int last_folder  = -1;   /* and the DCIM folder it went into (100, 101, ...) */
static int write_failed = 0;    /* the last write to the card didn't work */
static volatile int load_due = 0;   /* "Load new roll" was pressed: our task does it */

static int saves_jpeg() { return pic_quality & 0x10000; }
static int saves_raw()  { return pic_quality & 0x60000; }

/* ------------------------------------------------------------ the camera */

/* Ask Canon's firmware to set itself up for this film. Each call waits a
 * little, because Canon applies a change in its own time. The picture
 * style goes first: contrast, saturation and so on belong to a style, so
 * they would otherwise change the old one. (M-Film's apply_film() in
 * ml-dev/fork/src/filmroll.c does it in this order too.) */
static void set_camera_for(const struct film *f)
{
    int style = f->picstyle;
    prop_request_change_wait(PROP_PICTURE_STYLE, &style, 4, 1000);
    msleep(100);

    lens_set_contrast(f->contrast);
    msleep(50);
    lens_set_sharpness(f->sharpness);
    msleep(50);
    if (f->picstyle != PS_MONO && f->picstyle != PS_USER1)
    {
        lens_set_saturation(f->saturation);
        msleep(50);
        lens_set_color_tone(f->color_tone);
        msleep(50);
    }

    lens_set_kelvin(f->kelvin);
    lens_set_wbs_gm(f->wb_gm);
    lens_set_wbs_ba(f->wb_ba);
}

static void load_roll()
{
    roll_film = COERCE(film_sel, 0, NFILMS - 1);
    roll_length = lengths[COERCE(length_sel, 0, COUNT(lengths) - 1)];
    roll_number++;
    frames_shot = 0;
    roll_loaded = 1;

    set_camera_for(&films[roll_film]);

    /* what Canon has saved so far isn't on this roll */
    last_file = get_shooting_card()->file_number;
    last_folder = get_shooting_card()->folder_number;

    beep();
    if (!saves_jpeg())
        NotifyBox(6000, "Roll %d loaded. Set Image quality to RAW+L for JPEGs", roll_number);
    else
        NotifyBox(4000, "Roll %d loaded: %s, %d frames", roll_number, films[roll_film].name, roll_length);
}

/* ------------------------------------------------------------ the log */

static void format_now(char *buf, int size)
{
    struct tm now;
    LoadCalendarFromRTC(&now);  /* the camera's own clock */
    snprintf(buf, size, "%04d-%02d-%02d %02d:%02d:%02d",
             now.tm_year + 1900, now.tm_mon + 1, now.tm_mday,
             now.tm_hour, now.tm_min, now.tm_sec);
}

static void write_line(int roll, int frame, const char *film, int folder, int number)
{
    char when[24], jpeg[16], raw[16], line[128];
    const char *prefix = get_file_prefix();

    format_now(when, sizeof(when));
    snprintf(jpeg, sizeof(jpeg), "%s%04d.JPG", prefix, number);
    snprintf(raw,  sizeof(raw),  "%s%04d.CR2", prefix, number);
    snprintf(line, sizeof(line), "%d,%d,%s,%s,%s,%03d%s,%s\n",
             roll, frame, film,
             saves_jpeg() ? jpeg : "", saves_raw() ? raw : "",
             folder, get_dcim_dir_suffix(), when);

    uint32_t size;
    int is_new = FIO_GetFileSize(LOG_PATH, &size) != 0;     /* non-zero: no such file yet */

    FILE *f = FIO_CreateFileOrAppend(LOG_PATH);
    if (!f)
    {
        write_failed = 1;
        return;
    }
    if (is_new)
    {
        const char *header = "roll,frame,film,jpeg,raw,folder,taken\n";
        FIO_WriteFile(f, header, strlen(header));
    }
    FIO_WriteFile(f, line, strlen(line));
    FIO_CloseFile(f);
    write_failed = 0;
}

/* One photo has been saved by Canon */
static void photo_taken(int folder, int number)
{
    if (!roll_loaded)
    {
        write_line(0, 0, "none", folder, number);
        beep();
        NotifyBox(3000, "No roll loaded: Shoot menu > Fuji-Canon > Load new roll");
        return;
    }

    frames_shot++;
    write_line(roll_number, frames_shot, films[roll_film].key, folder, number);

    if (!saves_jpeg())
        NotifyBox(4000, "Frame %d has no JPEG. Set Image quality to RAW+L", frames_shot);

    if (frames_shot >= roll_length)
    {
        roll_loaded = 0;
        beep_times(2);
        NotifyBox(6000, "Roll %d finished. Load a new roll to keep shooting", roll_number);
    }
}

/* Canon adds 1 to its file number for every photo it saves. If the number
 * has moved since we last looked, each photo in between counts: that way a
 * burst of shots is counted too. */
static void check_for_new_photos()
{
    struct card_info *card = get_shooting_card();
    int now = card->file_number;
    int folder = card->folder_number;

    if (now == last_file)
        return;

    int prev = last_file;
    int prev_folder = last_folder;
    last_file = now;
    last_folder = folder;

    int count = now - prev;
    if (count < 0)
        count += 9999;          /* IMG_9999 is followed by IMG_0001 */
    if (prev < 0 || count > 50)
        return;                 /* card swapped or counter reset: start again from here */

    for (int i = 1; i <= count; i++)
    {
        int number = (prev + i - 1) % 9999 + 1;
        /* after IMG_9999 Canon starts a new folder; the photos from before
         * that are still in the old one */
        int in_folder = (now < prev && number > now) ? prev_folder : folder;
        photo_taken(in_folder, number);
    }
}

static void fujican_task()
{
    while (!ml_started)
        msleep(100);

    last_file = get_shooting_card()->file_number;
    last_folder = get_shooting_card()->folder_number;

    while (!ml_shutdown_requested)      /* until the camera is switched off */
    {
        if (load_due)
        {
            load_due = 0;
            load_roll();
        }
        check_for_new_photos();
        msleep(200);                    /* look five times a second */
    }
}

/* ------------------------------------------------------------ the menu */

static MENU_UPDATE_FUNC(roll_update)
{
    if (roll_loaded)
    {
        MENU_SET_VALUE("%d/%d", frames_shot, roll_length);
        MENU_SET_RINFO("%s", films[COERCE(roll_film, 0, NFILMS - 1)].name);
    }
    else
    {
        MENU_SET_VALUE("No roll");
    }
    if (write_failed)
        MENU_SET_WARNING(MENU_WARN_ADVICE, "Couldn't write FUJICAN.CSV. Is the card full or locked?");
}

static MENU_SELECT_FUNC(load_select)
{
    load_due = 1;               /* changing Canon's settings takes a moment: our task does it */
}

static MENU_UPDATE_FUNC(load_update)
{
    if (roll_loaded)
        MENU_SET_WARNING(MENU_WARN_INFO, "This ends roll %d at frame %d and starts a new one.", roll_number, frames_shot);
}

static struct menu_entry fujican_menu[] =
{
    {
        .name     = "Fuji-Canon",
        .select   = menu_open_submenu,
        .update   = roll_update,
        .icon_type = IT_SUBMENU,
        .help     = "Load a roll with a Fujifilm look. Every photo is listed in FUJICAN.CSV.",
        .children = (struct menu_entry[]) {
            {
                .name    = "Look",
                .priv    = &film_sel,
                .max     = NFILMS - 1,
                .choices = film_names,
                .help    = "The Fujifilm look for the next roll you load.",
            },
            {
                .name    = "Frames",
                .priv    = &length_sel,
                .max     = COUNT(lengths) - 1,
                .choices = length_names,
                .help    = "How many photos the next roll holds.",
            },
            {
                .name      = "Load new roll",
                .select    = load_select,
                .update    = load_update,
                .icon_type = IT_ACTION,
                .help      = "Sets Canon's picture style and white balance for this look.",
            },
            MENU_EOL,
        },
    },
};

/* ------------------------------------------------------------ the module */

static unsigned int fujican_init()
{
    for (int i = 0; i < NFILMS; i++)
        film_names[i] = films[i].name;

    menu_add("Shoot", fujican_menu, COUNT(fujican_menu));
    task_create("fujican", 0x1e, 0x1000, fujican_task, 0);
    return 0;
}

static unsigned int fujican_deinit()
{
    return 0;
}

MODULE_INFO_START()
    MODULE_INIT(fujican_init)
    MODULE_DEINIT(fujican_deinit)
MODULE_INFO_END()

MODULE_CONFIGS_START()
    MODULE_CONFIG(film_sel)
    MODULE_CONFIG(length_sel)
    MODULE_CONFIG(roll_loaded)
    MODULE_CONFIG(roll_number)
    MODULE_CONFIG(roll_film)
    MODULE_CONFIG(roll_length)
    MODULE_CONFIG(frames_shot)
MODULE_CONFIGS_END()
