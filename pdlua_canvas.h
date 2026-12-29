/* Included by both Lua backends. */
#define CANVAS_MT "pdlua.Canvas"

static t_float (*canvas_sr_fn)(t_canvas *);
static int (*canvas_length_fn)(t_canvas *);
static int (*canvas_switch_fn)(t_canvas *);

static t_canvas *pdlua_checkcanvas(lua_State *L)
{
    t_gpointer *gp = luaL_checkudata(L, 1, CANVAS_MT);
    if (!gp->gp_stub || gp->gp_stub->gs_which != GP_GLIST)
        luaL_error(L, "canvas has been deleted");
    return gp->gp_stub->gs_un.gs_glist;
}

static int pdlua_canvas_gc(lua_State *L)
{
    gpointer_unset(luaL_checkudata(L, 1, CANVAS_MT));
    return 0;
}

static int pdlua_pushcanvas(lua_State *L, t_canvas *canvas)
{
    if (!canvas) {
        lua_pushnil(L);
        return 1;
    }
    lua_getfield(L, LUA_REGISTRYINDEX, CANVAS_MT ".cache");
    lua_pushlightuserdata(L, canvas->gl_stub);
    lua_rawget(L, -2);
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        t_gpointer *gp = lua_newuserdata(L, sizeof(*gp));
        gpointer_init(gp);
        gpointer_setglist(gp, canvas, NULL);
        luaL_getmetatable(L, CANVAS_MT);
        lua_setmetatable(L, -2);
        lua_pushlightuserdata(L, canvas->gl_stub);
        lua_pushvalue(L, -2);
        lua_rawset(L, -4);
    }
    return 1;
}

static int pdlua_object_canvas(lua_State *L)
{
    luaL_checktype(L, 1, LUA_TLIGHTUSERDATA);
    t_pdlua *o = lua_touserdata(L, 1);
    return pdlua_pushcanvas(L, o->canvas);
}

static int pdlua_canvas_args(lua_State *L)
{
    int argc;
    t_atom *argv;
    t_canvas *canvas = pdlua_checkcanvas(L);
    canvas_setcurrent(canvas);
    canvas_getargs(&argc, &argv);
    canvas_unsetcurrent(canvas);
    pdlua_pushatomtable(argc, argv);
    return 1;
}

static int pdlua_canvas_directory(lua_State *L)
{
    lua_pushstring(L, canvas_getdir(pdlua_checkcanvas(L))->s_name);
    return 1;
}

static int pdlua_canvas_dollar(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    lua_pushstring(L, canvas_realizedollar(canvas, gensym(luaL_checkstring(L, 2)))->s_name);
    return 1;
}

static int pdlua_canvas_parent(lua_State *L)
{
    return pdlua_pushcanvas(L, pdlua_checkcanvas(L)->gl_owner);
}

static int pdlua_canvas_document(lua_State *L)
{
    return pdlua_pushcanvas(L, canvas_getrootfor(pdlua_checkcanvas(L)));
}

static int pdlua_canvas_abstraction(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    lua_pushboolean(L, canvas->gl_owner && canvas_isabstraction(canvas));
    return 1;
}

static int pdlua_canvas_filename(lua_State *L)
{
    char path[MAXPDSTRING];
    canvas_makefilename(pdlua_checkcanvas(L), luaL_checkstring(L, 2), path, sizeof(path));
    lua_pushstring(L, path);
    return 1;
}

static int pdlua_canvas_findfile(lua_State *L)
{
    char dir[MAXPDSTRING], *name;
    int fd = canvas_open(pdlua_checkcanvas(L), luaL_checkstring(L, 2), "",
        dir, &name, sizeof(dir), 1);
    if (fd < 0) lua_pushnil(L);
    else {
        sys_close(fd);
        lua_pushfstring(L, "%s/%s", dir, name);
    }
    return 1;
}

static int pdlua_canvas_editmode(lua_State *L)
{
    lua_pushboolean(L, pdlua_checkcanvas(L)->gl_edit);
    return 1;
}

static int pdlua_canvas_selected(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    luaL_checktype(L, 2, LUA_TTABLE);
    lua_getfield(L, 2, "_object");
    luaL_argcheck(L, lua_islightuserdata(L, -1), 2, "expected a live pdlua object");
    t_pdlua *o = lua_touserdata(L, -1);
#ifdef PLUGDATA
    lua_pushboolean(L, o->canvas == canvas && o->gfx.is_selected);
#else
    lua_pushboolean(L, glist_isselected(canvas, &o->pd.te_g));
#endif
    return 1;
}

static int pdlua_canvas_fontsize(lua_State *L)
{
    lua_pushinteger(L, glist_getfont(pdlua_checkcanvas(L)));
    return 1;
}

static int pdlua_text_bounds(lua_State *L)
{
    int size = luaL_checkinteger(L, 1);
    const char *text = luaL_checkstring(L, 2);
#ifdef PLUGDATA
    t_float w, h;
    plugdata_graphics->text_size(text, size, &w, &h);
    lua_pushnumber(L, w);
    lua_pushnumber(L, h);
#else
    int lines = 1, len = 0, maxlen = 0;
    for (const char *c = text; *c; c++) {
        if (*c == '\n') { lines++; len = 0; }
        else if ((*c & 0xC0) != 0x80 && ++len > maxlen) maxlen = len;
    }
    lua_pushinteger(L, maxlen * sys_zoomfontwidth(size, 1, 0));
    lua_pushinteger(L, lines * sys_zoomfontheight(size, 1, 0));
#endif
    return 2;
}

static int pdlua_canvas_dspstate(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    if (!canvas_switch_fn) return luaL_error(L, "canvas DSP state unavailable in this Pd version");
    int on = pd_getdspstate();
    /* canvas_getswitchedon() only looks at the nearest block~ */
    for (; on && canvas; canvas = canvas->gl_owner) on = canvas_switch_fn(canvas);
    lua_pushboolean(L, on);
    return 1;
}

static int pdlua_canvas_samplerate(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    if (!canvas_sr_fn) return luaL_error(L, "canvas sample rate unavailable in this Pd version");
    lua_pushnumber(L, canvas_sr_fn(canvas));
    return 1;
}

static int pdlua_canvas_signallength(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    if (!canvas_length_fn) return luaL_error(L, "canvas block size unavailable in this Pd version");
    lua_pushinteger(L, canvas_length_fn(canvas));
    return 1;
}

/* Head of Pd's private t_block, unchanged since canvas_getsignallength() appeared in 0.54 */
typedef struct { t_object obj; int calcsize, overlap; } t_pdlua_block;

static int pdlua_canvas_overlap(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    if (!canvas_length_fn) return luaL_error(L, "canvas overlap unavailable in this Pd version");
    int overlap = 1;
    for (; canvas; canvas = canvas->gl_owner)
        for (t_gobj *g = canvas->gl_list; g; g = g->g_next)
            if (!strcmp(class_getname(pd_class(&g->g_pd)), "block~")) {
                overlap *= ((t_pdlua_block *)g)->overlap;
                break;
            }
    lua_pushinteger(L, overlap);
    return 1;
}

static int pdlua_canvas_name(lua_State *L)
{
    lua_pushstring(L, pdlua_checkcanvas(L)->gl_name->s_name);
    return 1;
}

/* The receive symbol of canvas:receive(), unique per canvas instance */
static t_symbol *pdlua_canvas_channel(t_canvas *canvas)
{
    char name[64];
    snprintf(name, sizeof(name), "#pdlua-canvas-%p", (void *)canvas->gl_stub);
    return global_gensym(name);
}

static int pdlua_canvas_channelname(lua_State *L)
{
    lua_pushstring(L, pdlua_canvas_channel(pdlua_checkcanvas(L))->s_name);
    return 1;
}

static int pdlua_canvas_send(lua_State *L)
{
    t_canvas *canvas = pdlua_checkcanvas(L);
    t_symbol *sel = gensym(luaL_checkstring(L, 2));
    luaL_checktype(L, 3, LUA_TTABLE);
    lua_settop(L, 3);
    int argc;
    t_atom *argv = pdlua_popatomtable(L, &argc, NULL);
    if (argc && !argv) return luaL_error(L, "invalid canvas message atoms");
    t_symbol *channel = pdlua_canvas_channel(canvas);
    pd_typedmess(&canvas->gl_pd, sel, argc, argv);
    if (channel->s_thing) pd_typedmess(channel->s_thing, sel, argc, argv);
    free(argv);
    return 0;
}

static void pdlua_canvas_init(lua_State *L)
{
    static const luaL_Reg methods[] = {
        {"args", pdlua_canvas_args}, {"directory", pdlua_canvas_directory},
        {"realize_dollar", pdlua_canvas_dollar}, {"parent", pdlua_canvas_parent},
        {"document", pdlua_canvas_document}, {"is_abstraction", pdlua_canvas_abstraction},
        {"make_filename", pdlua_canvas_filename}, {"find_file", pdlua_canvas_findfile},
        {"is_edit_mode", pdlua_canvas_editmode}, {"is_selected", pdlua_canvas_selected},
        {"font_size", pdlua_canvas_fontsize}, {"is_dsp_on", pdlua_canvas_dspstate},
        {"sample_rate", pdlua_canvas_samplerate}, {"signal_length", pdlua_canvas_signallength},
        {"overlap", pdlua_canvas_overlap}, {"name", pdlua_canvas_name},
        {"send", pdlua_canvas_send}, {NULL, NULL}
    };
    lua_newtable(L);
    lua_newtable(L);
    lua_pushliteral(L, "v");
    lua_setfield(L, -2, "__mode");
    lua_setmetatable(L, -2);
    lua_setfield(L, LUA_REGISTRYINDEX, CANVAS_MT ".cache");

    luaL_newmetatable(L, CANVAS_MT);
    lua_pushcfunction(L, pdlua_canvas_gc);
    lua_setfield(L, -2, "__gc");
    lua_newtable(L);
    for (const luaL_Reg *m = methods; m->name; ++m) {
        lua_pushcfunction(L, m->func);
        lua_setfield(L, -2, m->name);
    }
    lua_pushvalue(L, -1);
    lua_setfield(L, -3, "__index");
    lua_setfield(L, -3, "Canvas");
    lua_pop(L, 1);

    lua_pushcfunction(L, pdlua_text_bounds);
    lua_setfield(L, -2, "text_bounds");
    lua_pushcfunction(L, pdlua_object_canvas);
    lua_setfield(L, -2, "_objectcanvas");
    lua_pushcfunction(L, pdlua_canvas_channelname);
    lua_setfield(L, -2, "_canvaschannel");
}
