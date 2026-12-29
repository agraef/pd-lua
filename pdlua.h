 /**
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 **/

#include "m_pd.h"
#ifdef PLUGDATA
#include "plugdata_graphics.h"
#endif

typedef enum {SCALE, TRANSLATE} transform_type;

typedef struct _gfx_transform
{
    transform_type type;
    t_float x, y;
} gfx_transform;

#define MAX_PENDING_PROPERTIES 128
#define MAX_PROPERTY_ARGS 8

typedef struct {
    char guitype[MAXPDSTRING];
    char method[MAXPDSTRING];
    int  argc;
    t_atom argv[MAX_PROPERTY_ARGS];
} t_pending_property;

typedef struct _pdlua_properties
{
#ifndef PLUGDATA
    t_pending_property pending[MAX_PENDING_PROPERTIES];
    int pending_count;
    t_symbol *current_frame_id;
    t_symbol *current_frame_name;
    t_symbol *properties_receiver;
    int property_count;
#ifndef PURR_DATA
    int frame_count;
    int max_col, max_row;
    int current_col, current_row;
#else
    t_symbol **property_method_callbacks;
    t_symbol **property_types;
#endif
#else
    void(*plugdata_properties_callback)(void*, t_symbol*, int, t_atom*); // Callback to add properties in plugdata
#endif
} t_pdlua_properties;

typedef struct _pdlua_gfx
{
    // Size variables
    int width, height;
    void *object;
#ifndef PLUGDATA
    char object_tag[128]; // Tcl/tk tag that is attached to all drawings
    char order_tag[64]; // Tag for invisible line, used to preserve correct object ordering
#ifdef PURR_DATA
    char current_item_tag[64]; // Per-item id for Purr Data's GUI
#endif
    char **layer_tags;
    int num_layers;
    char *current_layer_tag;
    gfx_transform *transforms;
    int num_transforms;
    char current_color[10]; // Keep track of current color

    // Variables to keep track of mouse position, button state and whether the mouse is inside the object
    int mouse_x, mouse_y, mouse_down, mouse_inside;
    int first_draw;
    int paint_generation;
    /* One pending repaint, delivered by sys_queuegui. layer 0 means all layers. */
    int repaint_queued;
    int repaint_first;
    int repaint_layer;
#ifndef PURR_DATA
    uint64_t *images;
    uint32_t *images_last_used;
    int num_images;
    int is_selected;
#endif
    struct pdlua_proxycanvas *proxycanvas;
#else
    int is_selected;
    int is_complete; // Set when a paint method reaches the end
#endif
} t_pdlua_gfx;


/** Pd object data. */
typedef struct pdlua
{
    t_object                pd;               // We are a Pd object.
    int                     inlets;           // Number of inlets.
    struct pdlua_proxyinlet *proxy_in;        // The inlets themselves.
    t_inlet                 **in;
    int                     outlets;          // Number of outlets.
    t_outlet                **out;            // The outlets themselves.
    int                     siginlets;        // Number of signal inlets.
    int                     sigoutlets;       // Number of signal outlets.
    int                     sig_warned;       // Flag for perform signal errors.
    int                     sig_count;        // Count of signal iolets for sig_nchans memory management.
    t_int*                  sig_nchans;       // Array of channel counts
    t_canvas                *canvas;          // The canvas that the object was created on.
    int                     has_gui;          // True if graphics are enabled.
    t_pdlua_gfx             gfx;              // Holds state for graphics.
    t_pdlua_properties      properties;       // Holds state for properties panel
    t_class                 *pdlua_class;     // Holds our class pointer.
    t_class                 *pdlua_class_gfx; // Holds our gfx class pointer.
    t_signal                **sp;             // Array of signal pointers for multichannel audio.
} t_pdlua;

static lua_State* __L();
