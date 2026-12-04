/* read_nodes, model_archive.c's walk of a downloaded kart's nodes, over two
 * nodes whose meshes share one polygon list, a strip of vertices 0 to 2. the
 * first mesh's vertex list writes them. the walk takes the second mesh only
 * where its own vertex list writes them too. cart_model_unpack then makes no
 * copy, writes no output and keeps no block. it refuses a PVM that doesn't
 * start on a word before it walks the nodes */
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "cart/model_archive.c"

/* the model's records, at these offsets: its root's offset, two nodes, two
 * meshes, a vertex list for each mesh, and the polygon list */
enum {
    ROOT_OFFSET = 0,
    FIRST_NODE = 4,
    SECOND_NODE = 56,
    FIRST_MESH = 108,
    SECOND_MESH = 132,
    FIRST_VERTICES = 156,
    SECOND_VERTICES = 204,
    SHARED_POLYGONS = 252,
    MODEL_BYTES = 268
};
/* a node's words: its flags, its mesh, then its child and its sibling */
enum { NODE_MESH = 4, NODE_CHILD = 44, NODE_SIBLING = 48 };
/* an archive's parts: its directory, the model, a texture list of one name
 * and a PVM, which starts on a word at PVM_PART */
enum {
    DIRECTORY_BYTES = 24,
    MODEL_PART = DIRECTORY_BYTES,
    TEXLIST_PART = MODEL_PART + MODEL_BYTES,
    TEXLIST_BYTES = 28,
    PVM_PART = TEXLIST_PART + TEXLIST_BYTES,
    PVM_BYTES = 8,
    ARCHIVE_BYTES = PVM_PART + 2 + PVM_BYTES
};
/* the blocks the heap has given, and those it has given and not taken back */
static int allocations, live_blocks;

void *syMalloc(Uint32 size)
{
    allocations++;
    live_blocks++;
    return malloc(size);
}

void *syCalloc(Uint32 count, Uint32 size)
{
    allocations++;
    live_blocks++;
    return calloc(count, size);
}

void syFree(void *block)
{
    if (block != NULL) {
        live_blocks--;
        free(block);
    }
}

Bool texture_load_pvm_memory(const void *archive, Uint32 size,
                             NJS_TEXLIST *target)
{
    (void)archive;
    (void)size;
    (void)target;
    assert(!"no model here passes the walk");
    return FALSE;
}

static void put_word(Uint8 *at, Uint32 word)
{
    at[0] = (Uint8)word;
    at[1] = (Uint8)(word >> 8);
    at[2] = (Uint8)(word >> 16);
    at[3] = (Uint8)(word >> 24);
}

static void put_half(Uint8 *at, Uint32 half)
{
    at[0] = (Uint8)half;
    at[1] = (Uint8)(half >> 8);
}

static void put_node(Uint8 *model, Uint32 at, Uint32 mesh, Uint32 sibling)
{
    put_word(model + at, NJD_EVAL_BREAK);
    put_word(model + at + NODE_MESH, mesh);
    put_word(model + at + NODE_CHILD, 0);
    put_word(model + at + NODE_SIBLING, sibling);
}

/* a vertex list of one NJD_CV chunk that writes 3 vertices from first */
static void put_vertices(Uint8 *model, Uint32 at, Uint32 first)
{
    put_word(model + at, NJD_CV | (1 + 3 * 3) << 16);
    put_word(model + at + 4, first | 3 << 16);
    put_word(model + at + 4 * 11, NJD_CE);
}

/* the model, whose second mesh's vertex list writes 3 vertices from
 * second_first */
static void build(Uint8 *model, Uint32 second_first)
{
    static const Uint16 polygons[] = {NJD_CS, 5, 1, 3, 0, 1, 2, NJD_CE};
    Uint32 i;

    memset(model, 0, MODEL_BYTES);
    put_word(model + ROOT_OFFSET, FIRST_NODE);
    put_node(model, FIRST_NODE, FIRST_MESH, SECOND_NODE);
    put_node(model, SECOND_NODE, SECOND_MESH, 0);
    put_word(model + FIRST_MESH, FIRST_VERTICES);
    put_word(model + FIRST_MESH + 4, SHARED_POLYGONS);
    put_word(model + SECOND_MESH, SECOND_VERTICES);
    put_word(model + SECOND_MESH + 4, SHARED_POLYGONS);
    put_vertices(model, FIRST_VERTICES, 0);
    put_vertices(model, SECOND_VERTICES, second_first);
    for (i = 0; i < sizeof(polygons) / sizeof(polygons[0]); i++) {
        put_half(model + SHARED_POLYGONS + 2 * i, polygons[i]);
    }
}

static Bool walks(Uint32 second_first)
{
    Uint8 model[MODEL_BYTES];
    struct model_graph graph;
    Bool walked;

    build(model, second_first);
    graph.bytes = model;
    graph.size = MODEL_BYTES;
    graph.textures = 0;
    graph.records = calloc(MODEL_BYTES, 1);
    assert(graph.records != NULL);
    walked = read_nodes(&graph, FIRST_NODE, 1);
    free(graph.records);
    return walked;
}

/* whether cart_model_unpack reads past the archive's parts, as far as the
 * walk's records, where the PVM lies pvm_part bytes in. the model fails the
 * walk, so the unpack writes no output and keeps no block either way */
static Bool reads_past_parts(Uint32 pvm_part)
{
    union {
        Uint32 alignment;
        Uint8 bytes[ARCHIVE_BYTES];
    } archive;
    Uint8 *texlist = archive.bytes + TEXLIST_PART;
    void *untouched = &untouched;
    NJS_CNK_OBJECT *object = untouched;
    NJS_TEXLIST *textures = untouched;
    void *model_buffer = untouched, *texture_buffer = untouched;
    struct cart_model_request request;

    memset(&archive, 0, sizeof(archive));
    put_word(archive.bytes, MODEL_PART);
    put_word(archive.bytes + 4, MODEL_BYTES);
    put_word(archive.bytes + 8, TEXLIST_PART);
    put_word(archive.bytes + 12, TEXLIST_BYTES);
    put_word(archive.bytes + 16, pvm_part);
    put_word(archive.bytes + 20, PVM_BYTES);
    build(archive.bytes + MODEL_PART, 1);
    /* the list's root at 4, its one slot at 12, whose name lies at 24 */
    put_word(texlist, 4);
    put_word(texlist + 4, 12);
    put_word(texlist + 8, 1);
    put_word(texlist + 12, 24);
    memcpy(texlist + 24, "kt", 3);
    request.object = &object;
    request.textures = &textures;
    request.archive = (struct cart_archive *)archive.bytes;
    request.archive_size = pvm_part + PVM_BYTES;
    request.model_buffer = &model_buffer;
    request.texture_buffer = &texture_buffer;
    allocations = 0;
    assert(!cart_model_unpack(&request));
    assert((void *)object == untouched && (void *)textures == untouched);
    assert(model_buffer == untouched && texture_buffer == untouched);
    assert(live_blocks == 0);
    return allocations != 0;
}

int main(void)
{
    assert(walks(0));
    assert(!walks(1));
    assert(reads_past_parts(PVM_PART));
    assert(!reads_past_parts(PVM_PART + 2));
    return 0;
}
