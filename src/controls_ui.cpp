/* CONTROLS pages (see controls_ui.h). */
#include "controls_ui.h"

#include <SDL.h>

#include <memory>
#include <vector>

namespace controls {

using neoui::Row;

static const char *const INPUT_NAMES[NGI_COUNT] = { "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "C", "D", "START", "SELECT",
                                                    "A+B", "C+D", "B+C", "A+B+C", "COIN" };

struct Ctx {
    NglInputMap *map;
    std::function<void()> changed;
    std::function<std::string(int)> pad_name;
    int cap_player = -1, cap_pad = 0, cap_input = -1;   /* the row waiting for input */
};

std::string key_name(int sc)
{
    if (sc <= 0 || sc >= SDL_NUM_SCANCODES) return "-";
    const char *n = SDL_GetKeyName(SDL_GetKeyFromScancode((SDL_Scancode)sc));   /* as labelled in the current layout */
    if (!n || !*n) n = SDL_GetScancodeName((SDL_Scancode)sc);
    return n && *n ? neoui::upper(n) : "KEY " + std::to_string(sc);
}

bool is_playstation_pad(const std::string &name)
{
    std::string n = neoui::upper(name);
    for (const char *k : { "PS3", "PS4", "PS5", "DUALSENSE", "DUALSHOCK", "PLAYSTATION" })
        if (n.find(k) != std::string::npos) return true;
    return false;
}

std::string pad_button_name(int b, bool ps)
{
    if (ps) {   /* SDL names buttons by position: A = bottom, B = right, X = left, Y = top */
        switch (b) {
        case NGI_PAD_LT: return "L2";
        case NGI_PAD_RT: return "R2";
        case SDL_CONTROLLER_BUTTON_A: return "CROSS";
        case SDL_CONTROLLER_BUTTON_B: return "CIRCLE";
        case SDL_CONTROLLER_BUTTON_X: return "SQUARE";
        case SDL_CONTROLLER_BUTTON_Y: return "TRIANGLE";
        case SDL_CONTROLLER_BUTTON_BACK: return "CREATE";
        case SDL_CONTROLLER_BUTTON_GUIDE: return "PS";
        case SDL_CONTROLLER_BUTTON_START: return "OPTIONS";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "L1";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "R1";
        case SDL_CONTROLLER_BUTTON_TOUCHPAD: return "TOUCHPAD";
        default: break;
        }
    }
    switch (b) {
    case NGI_PAD_NONE: return "-";
    case NGI_PAD_LT: return "LT";
    case NGI_PAD_RT: return "RT";
    case SDL_CONTROLLER_BUTTON_A: return "A";
    case SDL_CONTROLLER_BUTTON_B: return "B";
    case SDL_CONTROLLER_BUTTON_X: return "X";
    case SDL_CONTROLLER_BUTTON_Y: return "Y";
    case SDL_CONTROLLER_BUTTON_BACK: return "BACK";
    case SDL_CONTROLLER_BUTTON_GUIDE: return "GUIDE";
    case SDL_CONTROLLER_BUTTON_START: return "START";
    case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "LEFT STICK";
    case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "RIGHT STICK";
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "LB";
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "RB";
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return "D-PAD UP";
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return "D-PAD DOWN";
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return "D-PAD LEFT";
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return "D-PAD RIGHT";
    default: {
        const char *n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)b);
        return n ? neoui::upper(n) : "BUTTON " + std::to_string(b);
    }
    }
}

/* keys the launcher itself uses while a game runs */
static bool reserved_key(int sc)
{
    switch (sc) {
    case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_F1: case SDL_SCANCODE_F5: case SDL_SCANCODE_F6: case SDL_SCANCODE_F7:
    case SDL_SCANCODE_F8: case SDL_SCANCODE_F11: case SDL_SCANCODE_F12: case SDL_SCANCODE_TAB:
        return true;
    default:
        return false;
    }
}

static std::string who(int player, int input)
{
    return "P" + std::to_string(player + 1) + " " + INPUT_NAMES[input];
}

static void set_key(neoui::Menu &menu, Ctx &c, int p, int i, int sc)
{
    std::string moved;
    if (sc)
        for (int q = 0; q < 2; q++)
            for (int j = 0; j < NGI_COUNT; j++)
                if ((q != p || j != i) && c.map->key[q][j] == sc) { c.map->key[q][j] = 0; moved = who(q, j); }
    c.map->key[p][i] = sc;
    c.changed();
    if (!moved.empty()) menu.say(key_name(sc) + " TAKEN FROM " + moved);
}

static bool ps_style(Ctx &c, int p) { return is_playstation_pad(c.pad_name(p)); }

static void set_pad(neoui::Menu &menu, Ctx &c, int p, int i, int b)
{
    std::string moved;
    if (b != NGI_PAD_NONE)
        for (int j = 0; j < NGI_COUNT; j++)
            if (j != i && c.map->pad[p][j] == b) { c.map->pad[p][j] = NGI_PAD_NONE; moved = who(p, j); }
    c.map->pad[p][i] = b;
    c.changed();
    if (!moved.empty()) menu.say(pad_button_name(b, ps_style(c, p)) + " TAKEN FROM " + moved);
}

static void start_capture(neoui::Menu &menu, std::shared_ptr<Ctx> c, int p, bool pad, int i)
{
    c->cap_player = p; c->cap_pad = pad; c->cap_input = i;
    neoui::Menu *m = &menu;
    menu.capture([m, c, p, pad, i](const SDL_Event *e) {
        bool done = false;
        if (e->type == SDL_KEYDOWN) {
            int sc = e->key.keysym.scancode;
            if (sc == SDL_SCANCODE_ESCAPE) done = true;
            else if (sc == SDL_SCANCODE_DELETE) {
                if (pad) set_pad(*m, *c, p, i, NGI_PAD_NONE); else set_key(*m, *c, p, i, 0);
                done = true;
            } else if (!pad) {
                if (reserved_key(sc)) m->say(key_name(sc) + " IS USED BY THE LAUNCHER");
                else { set_key(*m, *c, p, i, sc); done = true; }
            }
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
            if (pad) { set_pad(*m, *c, p, i, e->cbutton.button); done = true; }
            else if (e->cbutton.button == SDL_CONTROLLER_BUTTON_B) done = true;   /* gamepad B cancels a key */
        } else if (e->type == SDL_CONTROLLERAXISMOTION && pad && e->caxis.value > 16000) {
            if (e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) { set_pad(*m, *c, p, i, NGI_PAD_LT); done = true; }
            if (e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) { set_pad(*m, *c, p, i, NGI_PAD_RT); done = true; }
        }
        return done;
    });
}

/* rows of a player page: 0 KEYBOARD, 1..10 keys, 11 GAMEPAD, 12 controller, 13..22 buttons, 23 reset */
enum { ROW_KEYS = 1, ROW_PADS = ROW_KEYS + NGI_COUNT + 2 };

static void player_page(neoui::Menu &menu, std::shared_ptr<Ctx> c, int p)
{
    neoui::Menu *m = &menu;
    menu.push("PLAYER " + std::to_string(p + 1), [m, c, p]() {
        std::vector<Row> rows;
        auto waiting = [m, c, p](bool pad, int i) {
            return m->capturing() && c->cap_player == p && c->cap_pad == pad && c->cap_input == i;
        };
        rows.push_back(neoui::header("KEYBOARD"));
        for (int i = 0; i < NGI_COUNT; i++) {
            Row r = neoui::action(INPUT_NAMES[i], [m, c, p, i]() { start_capture(*m, c, p, false, i); },
                                  "A: new key, Esc cancels, Del clears");
            r.value = [m, c, p, i, waiting]() {
                return waiting(false, i) ? "PRESS A KEY " + std::to_string(m->capture_seconds_left()) : key_name(c->map->key[p][i]);
            };
            if (!c->map->key[p][i]) r.value_col = neoui::COL_GREY;
            if (waiting(false, i)) r.value_col = neoui::COL_YELLOW;
            rows.push_back(r);
        }
        rows.push_back(neoui::header("GAMEPAD"));
        std::string name = c->pad_name(p);
        Row ctl = neoui::info("CONTROLLER", name.empty() ? "NOT CONNECTED" : neoui::upper(name));
        if (name.empty()) ctl.value_col = neoui::COL_GREY;
        rows.push_back(ctl);
        for (int i = 0; i < NGI_COUNT; i++) {
            Row r = neoui::action(INPUT_NAMES[i], [m, c, p, i]() { start_capture(*m, c, p, true, i); },
                                  "A: new button or trigger");
            r.value = [m, c, p, i, waiting]() {
                return waiting(true, i) ? "PRESS A BUTTON " + std::to_string(m->capture_seconds_left())
                                        : pad_button_name(c->map->pad[p][i], ps_style(*c, p));
            };
            if (c->map->pad[p][i] == NGI_PAD_NONE) r.value_col = neoui::COL_GREY;
            if (waiting(true, i)) r.value_col = neoui::COL_YELLOW;
            rows.push_back(r);
        }
        rows.push_back(neoui::action("RESET PLAYER " + std::to_string(p + 1), [c, p]() {
            NglInputMap d;
            ngl_input_defaults(&d);
            for (int i = 0; i < NGI_COUNT; i++) { c->map->key[p][i] = d.key[p][i]; c->map->pad[p][i] = d.pad[p][i]; }
            for (int i = 0; i < NGI_COUNT; i++)          /* keys the other player took meanwhile */
                for (int j = 0; j < NGI_COUNT; j++)
                    if (c->map->key[1 - p][j] == c->map->key[p][i]) c->map->key[1 - p][j] = 0;
            c->changed();
        }, "the default keys and buttons of this player"));
        return rows;
    }, [m, c, p](int key, int sel) {
        if (key != neoui::K_Y) return false;
        if (sel >= ROW_KEYS && sel < ROW_KEYS + NGI_COUNT) set_key(*m, *c, p, sel - ROW_KEYS, 0);
        else if (sel >= ROW_PADS && sel < ROW_PADS + NGI_COUNT) set_pad(*m, *c, p, sel - ROW_PADS, NGI_PAD_NONE);
        return true;
    }, "A:SET  Y:CLEAR  B:BACK");
}

void open(neoui::Menu &menu, NglInputMap &map, std::function<void()> changed, std::function<std::string(int)> pad_name)
{
    auto c = std::make_shared<Ctx>();
    c->map = &map;
    c->changed = std::move(changed);
    c->pad_name = std::move(pad_name);
    neoui::Menu *m = &menu;
    menu.push("CONTROLS", [m, c]() {
        std::vector<Row> rows;
        for (int p = 0; p < 2; p++) {
            rows.push_back(neoui::page_row("PLAYER " + std::to_string(p + 1), [m, c, p]() { player_page(*m, c, p); },
                                           p == 0 ? "first gamepad and keyboard" : "second gamepad and keyboard", true,
                                           [c, p]() {
                                               std::string n = c->pad_name(p);
                                               return n.empty() ? std::string("KEYBOARD") : neoui::upper(n);
                                           }));
        }
        rows.push_back(neoui::action("RESET ALL TO DEFAULTS", [c]() { ngl_input_defaults(c->map); c->changed(); }));
        return rows;
    });
}

} // namespace controls
