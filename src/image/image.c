#include "image.h"
#include "icons.h"

#include <stdlib.h>
#include <string.h>

/* PlutoSVG reads SVGs and draws them with PlutoVG. Both are private to this
   file. */
#include <plutosvg.h>

/* stb_image_write is private to this file. It runs out of memory the way the
   rest of hud does, and writes no files. */
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#define STBIW_MALLOC(size) hud_realloc(NULL, (size), 1)
#define STBIW_REALLOC(block, size) hud_realloc((block), (size), 1)
#define STBIW_FREE(block) free(block)
#include "stb_image_write.h"

/* The most pixels on a side. Well within what stb_image_write can encode. */
enum { MAX_SIDE = 8192 };

/* A channel premultiplied by alpha, as it was before, rounded. */
static uint8_t straight(uint32_t channel, uint32_t alpha)
{
    uint32_t value = alpha ? (channel * 255 + alpha / 2) / alpha : 0;
    return (uint8_t)(value < 255 ? value : 255);
}

uint8_t *image_png(const uint32_t *pixels, int width, int height, bool alpha, size_t *size)
{
    *size = 0;
    if (width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE)
        return NULL;

    size_t count = (size_t)width * (size_t)height;
    int channels = alpha ? 4 : 3;
    uint8_t *out = hud_realloc(NULL, count, (size_t)channels);
    for (size_t i = 0; i < count; i++) {
        uint32_t p = pixels[i], a = alpha ? p >> 24 : 255;
        uint8_t *o = out + (size_t)channels * i;
        o[0] = straight(p >> 16 & 0xFF, a);
        o[1] = straight(p >> 8 & 0xFF, a);
        o[2] = straight(p & 0xFF, a);
        if (alpha)
            o[3] = (uint8_t)a;
    }
    int len = 0;
    uint8_t *png = stbi_write_png_to_mem(out, 0, width, height, channels, &len);
    free(out);
    if (png)
        *size = (size_t)len;
    return png;
}

/* The largest SVG read. */
#define MAX_SVG ((size_t)4 << 20)

/* Pixels kept after image_trim. */
#define MAX_KEPT ((size_t)64 << 20)

/* Pixels drawn at one size. */
typedef struct {
    int width, height;
    uint32_t *pixels;
    uint64_t used; /* when last asked for, by the library's clock */
} drawing;

/* An SVG loaded under a name, and the sizes it has been drawn at. */
typedef struct {
    char *name;
    size_t name_len;
    plutosvg_document_t *document;
    float width, height;
    drawing *drawings;
    size_t drawing_count;
} image;

struct image_library {
    image *images;
    size_t count;
    uint64_t clock;
    size_t kept; /* bytes of pixels in all drawings */
};

image_library *image_library_new(void)
{
    image_library *library = hud_realloc(NULL, 1, sizeof *library);
    *library = (image_library){0};
    return library;
}

static void drop_drawings(image_library *library, image *img)
{
    for (size_t i = 0; i < img->drawing_count; i++) {
        library->kept -= (size_t)img->drawings[i].width * (size_t)img->drawings[i].height * 4;
        free(img->drawings[i].pixels);
    }
    free(img->drawings);
    img->drawings = NULL;
    img->drawing_count = 0;
}

static void drop_image(image_library *library, image *img)
{
    drop_drawings(library, img);
    plutosvg_document_destroy(img->document);
    free(img->name);
}

void image_library_free(image_library *library)
{
    if (!library)
        return;
    for (size_t i = 0; i < library->count; i++)
        drop_image(library, &library->images[i]);
    free(library->images);
    free(library);
}

static image *find_loaded(const image_library *library, hud_str name)
{
    for (size_t i = 0; i < library->count; i++) {
        image *img = &library->images[i];
        if (hud_str_equal((hud_str){img->name, img->name_len}, name))
            return img;
    }
    return NULL;
}

/* Names starting with "hud." are the built-in icons. */
static bool built_in(hud_str name)
{
    return name.len >= 4 && memcmp(name.data, "hud.", 4) == 0;
}

static const char *load(image_library *library, hud_str name, const uint8_t *bytes, size_t len);

/* An image by name, loading a built-in icon the first time it is asked for. */
static image *find(image_library *library, hud_str name)
{
    image *img = find_loaded(library, name);
    size_t len;
    const uint8_t *icon = img || !built_in(name) ? NULL : image_icon(name, &len);
    if (icon && load(library, name, icon, len) == NULL)
        img = find_loaded(library, name);
    return img;
}

/* PlutoSVG keeps the text it reads, so it is given a copy to free. */
static void free_copy(void *copy)
{
    free(copy);
}

const char *image_load(image_library *library, hud_str name, const uint8_t *bytes, size_t len)
{
    if (built_in(name))
        return "names starting with hud. are built in";
    return load(library, name, bytes, len);
}

static const char *load(image_library *library, hud_str name, const uint8_t *bytes, size_t len)
{
    if (len == 0)
        return "the SVG is empty";
    if (len > MAX_SVG)
        return "the SVG is larger than 4 MB";

    char *copy = hud_realloc(NULL, len, 1);
    memcpy(copy, bytes, len);
    /* Percentages of the size it is drawn at are unknown, given as -1. */
    plutosvg_document_t *document =
        plutosvg_document_load_from_data(copy, (int)len, -1, -1, free_copy, copy);
    if (!document)
        return "the SVG cannot be read";
    float width = plutosvg_document_get_width(document);
    float height = plutosvg_document_get_height(document);
    if (!(width > 0 && width <= (float)HUD_MAX_SIZE && height > 0 && height <= (float)HUD_MAX_SIZE)) {
        plutosvg_document_destroy(document);
        return "the SVG's size is out of range";
    }

    image *img = find_loaded(library, name);
    if (img) {
        drop_drawings(library, img);
        plutosvg_document_destroy(img->document);
    } else {
        library->images = hud_realloc(library->images, library->count + 1, sizeof *library->images);
        img = &library->images[library->count++];
        *img = (image){0};
        img->name = hud_realloc(NULL, name.len, 1);
        if (name.len)
            memcpy(img->name, name.data, name.len);
        img->name_len = name.len;
    }
    img->document = document;
    img->width = width;
    img->height = height;
    return NULL;
}

bool image_unload(image_library *library, hud_str name)
{
    image *img = built_in(name) ? NULL : find_loaded(library, name);
    if (!img)
        return false;
    drop_image(library, img);
    *img = library->images[--library->count];
    return true;
}

bool image_size(image_library *library, hud_str name, float *width, float *height)
{
    const image *img = find(library, name);
    if (!img)
        return false;
    *width = img->width;
    *height = img->height;
    return true;
}

const uint32_t *image_pixels(image_library *library, hud_str name, int width, int height)
{
    image *img = find(library, name);
    if (!img || width < 1 || height < 1 || width > MAX_SIDE || height > MAX_SIDE)
        return NULL;
    library->clock++;
    for (size_t i = 0; i < img->drawing_count; i++) {
        drawing *d = &img->drawings[i];
        if (d->width == width && d->height == height) {
            d->used = library->clock;
            return d->pixels;
        }
    }

    size_t count = (size_t)width * (size_t)height;
    uint32_t *pixels = hud_realloc(NULL, count, 4);
    memset(pixels, 0, count * 4);
    plutovg_surface_t *surface = plutovg_surface_create_for_data((unsigned char *)pixels, width, height, width * 4);
    plutovg_canvas_t *canvas = plutovg_canvas_create(surface);
    plutovg_canvas_scale(canvas, (float)width / img->width, (float)height / img->height);
    plutosvg_document_render(img->document, NULL, canvas, NULL, NULL, NULL);
    plutovg_canvas_destroy(canvas);
    plutovg_surface_destroy(surface);

    img->drawings = hud_realloc(img->drawings, img->drawing_count + 1, sizeof *img->drawings);
    img->drawings[img->drawing_count++] = (drawing){width, height, pixels, library->clock};
    library->kept += count * 4;
    return pixels;
}

void image_trim(image_library *library)
{
    while (library->kept > MAX_KEPT) {
        image *oldest_image = NULL;
        size_t oldest = 0;
        for (size_t i = 0; i < library->count; i++) {
            image *img = &library->images[i];
            for (size_t j = 0; j < img->drawing_count; j++)
                if (!oldest_image || img->drawings[j].used < oldest_image->drawings[oldest].used) {
                    oldest_image = img;
                    oldest = j;
                }
        }
        drawing *d = &oldest_image->drawings[oldest];
        library->kept -= (size_t)d->width * (size_t)d->height * 4;
        free(d->pixels);
        *d = oldest_image->drawings[--oldest_image->drawing_count];
    }
}
