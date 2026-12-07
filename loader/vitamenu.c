/**
 * @file  vitamenu.c
 * @brief Adapter connecting Zenonia 3 port to shared menu-extras-vita (vita_menu).
 */

#include "vitamenu.h"
#include "vita_menu.h"
#include "config.h"
#include "audio.h"

#include <stddef.h>

extern int gl_active;
extern GLint g_engine_fb_tex;
extern int g_engine_fb_tex_w, g_engine_fb_tex_h;
extern void set_text_language(int old, int lang);
extern void apply_fps(void);

static int cur_lang = 0;

static const vita_menu_action_t zen3_actions[ACT_COUNT] = {
    { "Move up",               SCE_CTRL_UP,       ACT_UP },
    { "Move down",             SCE_CTRL_DOWN,     ACT_DOWN },
    { "Move left",             SCE_CTRL_LEFT,     ACT_LEFT },
    { "Move right",            SCE_CTRL_RIGHT,    ACT_RIGHT },
    { "Attack / OK",           SCE_CTRL_CROSS,    ACT_OK },
    { "Back / Cancel / Menu",  SCE_CTRL_CIRCLE,   ACT_BACK },
    { "Skip / Special (#)",    SCE_CTRL_TRIANGLE, ACT_SKIP },
    { "Map / Quick item",      SCE_CTRL_SQUARE,   ACT_MAP },
    { "Save",                  SCE_CTRL_LTRIGGER, ACT_SAVE },
};

static void sync_from_cfg(const vita_menu_config_t *cfg, void *ctx) {
    (void) ctx;

    cfg_vbuttons_opacity = cfg->vbuttons_visible ? 100 : 0;

    for (int i = 0; i < ACT_COUNT; i++) {
        cfg_binds[i] = cfg->bindings[i];
    }

    cfg_aspect = cfg->aspect_original ? 1 : 0;

    int want_smooth = !cfg->filter_nearest;
    if (cfg_smooth != want_smooth) {
        cfg_smooth = want_smooth;
        if (gl_active && g_engine_fb_tex) {
            glBindTexture(GL_TEXTURE_2D, (GLuint) g_engine_fb_tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, cfg_smooth ? GL_LINEAR : GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, cfg_smooth ? GL_LINEAR : GL_NEAREST);
        }
    }

    cfg_msaa = cfg->msaa;
    cfg_fxaa = 0; /* Replaced by safe CRT/LCD/Sharpen overlays in vita_menu */
    cfg_show_fps = (cfg->fps_counter > 0) ? 1 : 0;

    int new_fps = (cfg->fps_limit == 0) ? 22 : (cfg->fps_limit == 2) ? 60 : 30;
    if (cfg_fps != new_fps) {
        cfg_fps = new_fps;
        if (gl_active) apply_fps();
    }

    audio_set_master_volume(cfg->audio_volume);

    if (cur_lang != cfg->lang && cfg->lang >= 0 && cfg->lang < LANG_COUNT) {
        int old = cur_lang;
        cur_lang = cfg->lang;
        cfg_lang = cur_lang;
        set_text_language(old, cur_lang);
    }
}

void vitamenu_init(void) {
    vita_menu_desc_t desc = {
        .game_title = "ZENONIA 3",
        .data_slug = "zenonia3",
        .app_version = "1.0.0",
        .github_repo = "MetalSyntax/zenonia3-psvita-port",
        .base_w = 400,
        .base_h = 240,
        .capabilities = VITA_CAP_VBUTTONS | VITA_CAP_STICK_DPAD | VITA_CAP_DEADZONE |
                        VITA_CAP_REAR_TOUCH | VITA_CAP_ASPECT | VITA_CAP_FILTER |
                        VITA_CAP_MSAA | VITA_CAP_SHADER | VITA_CAP_FPS_LIMIT |
                        VITA_CAP_FPS_COUNTER | VITA_CAP_POWER_PROFILE | VITA_CAP_LANG |
                        VITA_CAP_AUDIO | VITA_CAP_GITHUB_UPDATE | VITA_CAP_GITHUB_ISSUE,
        .actions = zen3_actions,
        .num_actions = ACT_COUNT,
        .on_apply = sync_from_cfg,
        .user_ctx = NULL,
    };

    vita_menu_init(&desc);

    const vita_menu_config_t *cfg = vita_menu_get_config();
    cfg_vbuttons_opacity = cfg->vbuttons_visible ? 100 : 0;
    for (int i = 0; i < ACT_COUNT; i++) {
        cfg_binds[i] = cfg->bindings[i];
    }
    cfg_aspect = cfg->aspect_original ? 1 : 0;
    cfg_smooth = !cfg->filter_nearest;
    cfg_msaa = cfg->msaa;
    cfg_fxaa = 0;
    cfg_show_fps = (cfg->fps_counter > 0) ? 1 : 0;
    cfg_fps = (cfg->fps_limit == 0) ? 22 : (cfg->fps_limit == 2) ? 60 : 30;
    cur_lang = (cfg->lang >= 0 && cfg->lang < LANG_COUNT) ? cfg->lang : 0;
    cfg_lang = cur_lang;
    audio_set_master_volume(cfg->audio_volume);
}

void vitamenu_save(void) { vita_menu_save(); }
uint32_t vitamenu_read_pad(const SceCtrlData *pad) { return vita_menu_read_pad(pad); }
SceGxmMultisampleMode vitamenu_msaa_mode(void) { return vita_menu_msaa_mode(); }

int vitamenu_active(void) { return vita_menu_active(); }
int vitamenu_previewing(void) { return vita_menu_previewing(); }
void vitamenu_open(void) { vita_menu_open(); }
void vitamenu_close(void) { vita_menu_close(); }

int vitamenu_update(uint32_t held, uint32_t pressed, const SceTouchData *touch) {
    return vita_menu_update(held, pressed, touch);
}

void vitamenu_render(void) { vita_menu_render(); }
void vitamenu_mark_stable(void) { vita_menu_mark_stable(); }

void vitamenu_draw(int screen_w, int screen_h) {
    if (!gl_active || !g_engine_fb_tex || g_engine_fb_tex_w <= 0 || g_engine_fb_tex_h <= 0)
        return;

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrthof(0.0f, (float) screen_w, (float) screen_h, 0.0f, -1.0f, 1.0f);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, (GLuint) g_engine_fb_tex);
    glTexEnvf(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);

    float u = 400.0f / (float) g_engine_fb_tex_w;
    float v = 240.0f / (float) g_engine_fb_tex_h;
    float x0 = cfg_aspect ? 27.0f : 0.0f;
    float x1 = cfg_aspect ? (float) (screen_w - 27) : (float) screen_w;
    float verts[8] = { x0, 0.0f,  x1, 0.0f,  x0, (float) screen_h,  x1, (float) screen_h };
    float uvs[8]   = { 0.0f, 0.0f,  u, 0.0f,  0.0f, v,  u, v };
    glVertexPointer(2, GL_FLOAT, 0, verts);
    glTexCoordPointer(2, GL_FLOAT, 0, uvs);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
}

void vitamenu_draw_fps(int fps) {
    (void) fps;
}
