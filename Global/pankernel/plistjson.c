/*
 * plist-json parser.
 *
 * Design notes:
 *  - errors are sticky and report a byte offset; the document is always
 *    releasable, success or not,
 *  - the tree is built as a sibling list and then flattened into contiguous
 *    arrays so lookups are pointer arithmetic (no recursion at read time),
 *  - all memory comes from one chunked bump arena over the caller's allocator,
 *    so the kernel never needs a general heap to read a plist.
 */
#include <pankernel/plistjson.h>
#include <libkern/pan_support.h>

#define PJ_MAX_DEPTH 48
#define PJ_CHUNK_MIN 2048u
#define PJ_ALIGNMENT 8u

typedef struct pj_chunk {
    struct pj_chunk *next;
    pan_size_t       used;
    pan_size_t       cap;
} pj_chunk_t;

typedef struct pj_node {
    pj_value_t       value;
    struct pj_node  *first;
    struct pj_node  *next;
    const char      *key;
} pj_node_t;

typedef struct pj_parser {
    const char  *start;
    const char  *cur;
    const char  *end;
    pj_doc_t    *doc;
    pj_chunk_t  *chunks;
    int          depth;
} pj_parser_t;

static void *pj_arena_alloc(pj_parser_t *ps, pan_size_t size)
{
    pan_size_t aligned = (size + (PJ_ALIGNMENT - 1u)) & ~(pan_size_t)(PJ_ALIGNMENT - 1u);
    pj_chunk_t *chunk;

    if (aligned == 0) {
        aligned = PJ_ALIGNMENT;
    }

    chunk = ps->chunks;
    if (chunk == NULL || (chunk->cap - chunk->used) < aligned) {
        pan_size_t cap = (aligned > PJ_CHUNK_MIN) ? aligned : PJ_CHUNK_MIN;
        pj_chunk_t *fresh;

        fresh = (pj_chunk_t *)ps->doc->alloc.alloc(ps->doc->alloc.ctx,
                                                   sizeof(pj_chunk_t) + cap);
        if (fresh == NULL) {
            return NULL;
        }
        fresh->next = ps->chunks;
        fresh->used = 0;
        fresh->cap = cap;
        ps->chunks = fresh;
        chunk = fresh;
    }

    {
        void *result = (void *)((unsigned char *)(chunk + 1) + chunk->used);
        chunk->used += aligned;
        return result;
    }
}

static pj_node_t *pj_fail(pj_parser_t *ps, const char *message)
{
    if (ps->doc->error == NULL) {
        ps->doc->error = message;
        ps->doc->error_offset = (pan_size_t)(ps->cur - ps->start);
    }
    return NULL;
}

static void pj_skip_ws(pj_parser_t *ps)
{
    while (ps->cur < ps->end) {
        char c = *ps->cur;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            ps->cur++;
        } else {
            break;
        }
    }
}

static int pj_match(pj_parser_t *ps, const char *literal)
{
    pan_size_t n = pan_strlen(literal);

    if ((pan_size_t)(ps->end - ps->cur) < n) {
        return 0;
    }
    if (pan_memcmp(ps->cur, literal, n) != 0) {
        return 0;
    }
    ps->cur += n;
    return 1;
}

static int pj_hex4(const char *p, const char *end, unsigned *out)
{
    unsigned value = 0;
    int i;

    if ((end - p) < 4) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        char c = p[i];
        unsigned digit;

        if (c >= '0' && c <= '9') {
            digit = (unsigned)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (unsigned)(c - 'a') + 10u;
        } else if (c >= 'A' && c <= 'F') {
            digit = (unsigned)(c - 'A') + 10u;
        } else {
            return 0;
        }
        value = (value << 4) | digit;
    }
    *out = value;
    return 1;
}

static int pj_utf8_encode(char *out, unsigned cp)
{
    if (cp < 0x80u) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800u) {
        out[0] = (char)(0xC0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    if (cp < 0x10000u) {
        out[0] = (char)(0xE0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        out[2] = (char)(0x80u | (cp & 0x3Fu));
        return 3;
    }
    out[0] = (char)(0xF0u | (cp >> 18));
    out[1] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
    out[2] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    out[3] = (char)(0x80u | (cp & 0x3Fu));
    return 4;
}

/*
 * Scans a string to bound its decoded size, then decodes it into the arena.
 * Assumes ps->cur points at the opening quote; advances past the closing one.
 */
static const char *pj_parse_string(pj_parser_t *ps, pan_size_t *out_len)
{
    const char *p;
    const char *q;
    const char *s;
    pan_size_t  need = 1;
    pan_size_t  n = 0;
    char       *buffer;

    if (ps->cur >= ps->end || *ps->cur != '"') {
        pj_fail(ps, "expected string");
        return NULL;
    }

    p = ps->cur + 1;
    q = p;
    while (q < ps->end && *q != '"') {
        if (*q == '\\') {
            if ((q + 1) >= ps->end) {
                break;
            }
            if (q[1] == 'u') {
                if ((q + 5) >= ps->end) {
                    break;
                }
                q += 6;
                need += 4;
            } else {
                q += 2;
                need += 1;
            }
        } else {
            q++;
            need += 1;
        }
    }

    if (q >= ps->end || *q != '"') {
        pj_fail(ps, "unterminated string");
        return NULL;
    }

    buffer = (char *)pj_arena_alloc(ps, need);
    if (buffer == NULL) {
        pj_fail(ps, "out of memory");
        return NULL;
    }

    s = p;
    while (s < q) {
        if (*s != '\\') {
            buffer[n++] = *s++;
            continue;
        }

        s++;
        switch (*s) {
        case '"':  buffer[n++] = '"';  s++; break;
        case '\\': buffer[n++] = '\\'; s++; break;
        case '/':  buffer[n++] = '/';  s++; break;
        case 'b':  buffer[n++] = '\b'; s++; break;
        case 'f':  buffer[n++] = '\f'; s++; break;
        case 'n':  buffer[n++] = '\n'; s++; break;
        case 'r':  buffer[n++] = '\r'; s++; break;
        case 't':  buffer[n++] = '\t'; s++; break;
        case 'u': {
            unsigned cp;

            s++;
            if (!pj_hex4(s, q, &cp)) {
                pj_fail(ps, "invalid unicode escape");
                return NULL;
            }
            s += 4;

            if (cp >= 0xD800u && cp <= 0xDBFFu && (s + 6) <= q &&
                s[0] == '\\' && s[1] == 'u') {
                unsigned low;

                if (pj_hex4(s + 2, q, &low) && low >= 0xDC00u && low <= 0xDFFFu) {
                    cp = 0x10000u + ((cp - 0xD800u) << 10) + (low - 0xDC00u);
                    s += 6;
                }
            }

            n += (pan_size_t)pj_utf8_encode(&buffer[n], cp);
            break;
        }
        default:
            pj_fail(ps, "invalid escape");
            return NULL;
        }
    }

    buffer[n] = '\0';
    ps->cur = q + 1;
    *out_len = n;
    return buffer;
}

static int pj_parse_number(pj_parser_t *ps, double *out)
{
    const char *p = ps->cur;
    const char *end = ps->end;
    double      value = 0.0;
    int         negative = 0;
    int         any = 0;

    if (p < end && (*p == '-' || *p == '+')) {
        negative = (*p == '-');
        p++;
    }
    while (p < end && *p >= '0' && *p <= '9') {
        value = (value * 10.0) + (double)(*p - '0');
        p++;
        any = 1;
    }
    if (p < end && *p == '.') {
        double scale = 0.1;

        p++;
        while (p < end && *p >= '0' && *p <= '9') {
            value += (double)(*p - '0') * scale;
            scale *= 0.1;
            p++;
            any = 1;
        }
    }
    if (!any) {
        return 0;
    }
    if (p < end && (*p == 'e' || *p == 'E')) {
        int exponent = 0;
        int exponent_negative = 0;
        int exponent_any = 0;

        p++;
        if (p < end && (*p == '-' || *p == '+')) {
            exponent_negative = (*p == '-');
            p++;
        }
        while (p < end && *p >= '0' && *p <= '9') {
            exponent = (exponent * 10) + (*p - '0');
            p++;
            exponent_any = 1;
        }
        if (!exponent_any) {
            return 0;
        }
        while (exponent-- > 0) {
            value = exponent_negative ? (value / 10.0) : (value * 10.0);
        }
    }

    *out = negative ? -value : value;
    ps->cur = p;
    return 1;
}

static pj_node_t *pj_parse_value(pj_parser_t *ps)
{
    pj_node_t *node;
    char       c;

    if (ps->depth >= PJ_MAX_DEPTH) {
        return pj_fail(ps, "nesting too deep");
    }
    if (ps->cur >= ps->end) {
        return pj_fail(ps, "unexpected end of input");
    }

    node = (pj_node_t *)pj_arena_alloc(ps, sizeof(*node));
    if (node == NULL) {
        return pj_fail(ps, "out of memory");
    }
    pan_memset(node, 0, sizeof(*node));

    c = *ps->cur;
    switch (c) {
    case '{': {
        pj_node_t *head = NULL;
        pj_node_t *tail = NULL;

        ps->cur++;
        ps->depth++;
        for (;;) {
            pj_node_t  *child;
            const char *key;
            pan_size_t  key_len;

            pj_skip_ws(ps);
            if (ps->cur < ps->end && *ps->cur == '}') {
                ps->cur++;
                break;
            }
            if (ps->cur >= ps->end) {
                return pj_fail(ps, "unterminated object");
            }

            key = pj_parse_string(ps, &key_len);
            if (key == NULL) {
                return NULL;
            }
            PAN_UNUSED(key_len);

            pj_skip_ws(ps);
            if (ps->cur >= ps->end || *ps->cur != ':') {
                return pj_fail(ps, "expected ':' after object key");
            }
            ps->cur++;
            pj_skip_ws(ps);

            child = pj_parse_value(ps);
            if (child == NULL) {
                return NULL;
            }
            child->key = key;
            if (tail != NULL) {
                tail->next = child;
            } else {
                head = child;
            }
            tail = child;

            pj_skip_ws(ps);
            if (ps->cur < ps->end && *ps->cur == ',') {
                ps->cur++;
                continue;
            }
            if (ps->cur < ps->end && *ps->cur == '}') {
                ps->cur++;
                break;
            }
            return pj_fail(ps, "expected ',' or '}' in object");
        }
        ps->depth--;

        node->value.type = PJ_OBJECT;
        node->first = head;
        return node;
    }
    case '[': {
        pj_node_t *head = NULL;
        pj_node_t *tail = NULL;

        ps->cur++;
        ps->depth++;
        for (;;) {
            pj_node_t *child;

            pj_skip_ws(ps);
            if (ps->cur < ps->end && *ps->cur == ']') {
                ps->cur++;
                break;
            }
            if (ps->cur >= ps->end) {
                return pj_fail(ps, "unterminated array");
            }

            child = pj_parse_value(ps);
            if (child == NULL) {
                return NULL;
            }
            if (tail != NULL) {
                tail->next = child;
            } else {
                head = child;
            }
            tail = child;

            pj_skip_ws(ps);
            if (ps->cur < ps->end && *ps->cur == ',') {
                ps->cur++;
                continue;
            }
            if (ps->cur < ps->end && *ps->cur == ']') {
                ps->cur++;
                break;
            }
            return pj_fail(ps, "expected ',' or ']' in array");
        }
        ps->depth--;

        node->value.type = PJ_ARRAY;
        node->first = head;
        return node;
    }
    case '"': {
        pan_size_t  len = 0;
        const char *string = pj_parse_string(ps, &len);

        if (string == NULL) {
            return NULL;
        }
        PAN_UNUSED(len);
        node->value.type = PJ_STRING;
        node->value.as.string = string;
        return node;
    }
    case 't':
        if (pj_match(ps, "true")) {
            node->value.type = PJ_BOOL;
            node->value.as.boolean = 1;
            return node;
        }
        return pj_fail(ps, "invalid literal");
    case 'f':
        if (pj_match(ps, "false")) {
            node->value.type = PJ_BOOL;
            node->value.as.boolean = 0;
            return node;
        }
        return pj_fail(ps, "invalid literal");
    case 'n':
        if (pj_match(ps, "null")) {
            node->value.type = PJ_NULL;
            return node;
        }
        return pj_fail(ps, "invalid literal");
    default:
        if (c == '-' || (c >= '0' && c <= '9')) {
            double number = 0.0;

            if (!pj_parse_number(ps, &number)) {
                return pj_fail(ps, "invalid number");
            }
            node->value.type = PJ_NUMBER;
            node->value.as.number = number;
            return node;
        }
        return pj_fail(ps, "unexpected character");
    }
}

/* Materialises the sibling list into contiguous arrays, depth first. */
static pan_status_t pj_flatten(pj_parser_t *ps, pj_node_t *node)
{
    pan_size_t count = 0;
    pj_node_t *child;

    if (node->value.type != PJ_ARRAY && node->value.type != PJ_OBJECT) {
        return PAN_OK;
    }

    for (child = node->first; child != NULL; child = child->next) {
        pan_status_t status = pj_flatten(ps, child);
        if (status != PAN_OK) {
            return status;
        }
        count++;
    }

    if (count > 0) {
        pj_value_t  *items;
        const char **keys = NULL;
        pan_size_t   i = 0;

        items = (pj_value_t *)pj_arena_alloc(ps, count * sizeof(pj_value_t));
        if (items == NULL) {
            return PAN_ENOMEM;
        }
        if (node->value.type == PJ_OBJECT) {
            keys = (const char **)pj_arena_alloc(ps, count * sizeof(const char *));
            if (keys == NULL) {
                return PAN_ENOMEM;
            }
        }
        for (child = node->first; child != NULL; child = child->next) {
            items[i] = child->value;
            if (keys != NULL) {
                keys[i] = child->key;
            }
            i++;
        }
        node->value.items = items;
        node->value.keys = keys;
        node->value.count = count;
    }

    return PAN_OK;
}

static void *pj_default_alloc(void *ctx, pan_size_t size)
{
    PAN_UNUSED(ctx);
    return malloc(size);
}

static void pj_default_free(void *ctx, void *ptr)
{
    PAN_UNUSED(ctx);
    free(ptr);
}

pj_allocator_t pj_allocator_default(void)
{
    pj_allocator_t alloc;

    alloc.alloc = pj_default_alloc;
    alloc.free = pj_default_free;
    alloc.ctx = NULL;
    return alloc;
}

pan_status_t pj_parse(pj_doc_t *doc, pj_allocator_t alloc,
                      const char *text, pan_size_t len)
{
    pj_parser_t ps;
    pj_node_t  *root;

    if (doc == NULL || text == NULL || len == 0 || alloc.alloc == NULL) {
        return PAN_EINVAL;
    }

    pan_memset(doc, 0, sizeof(*doc));
    doc->alloc = alloc;

    pan_memset(&ps, 0, sizeof(ps));
    ps.start = text;
    ps.cur = text;
    ps.end = text + len;
    ps.doc = doc;

    pj_skip_ws(&ps);
    root = pj_parse_value(&ps);
    if (root == NULL) {
        doc->arena_state = ps.chunks;
        return PAN_EINVAL;
    }

    pj_skip_ws(&ps);
    if (ps.cur != ps.end) {
        pj_fail(&ps, "trailing data after document");
        doc->arena_state = ps.chunks;
        return PAN_EINVAL;
    }

    if (pj_flatten(&ps, root) != PAN_OK) {
        pj_fail(&ps, "out of memory");
        doc->arena_state = ps.chunks;
        return PAN_ENOMEM;
    }

    doc->arena_state = ps.chunks;
    doc->root = &root->value;
    return PAN_OK;
}

void pj_free(pj_doc_t *doc)
{
    pj_chunk_t *chunk;

    if (doc == NULL) {
        return;
    }
    chunk = (pj_chunk_t *)doc->arena_state;
    while (chunk != NULL) {
        pj_chunk_t *next = chunk->next;
        doc->alloc.free(doc->alloc.ctx, chunk);
        chunk = next;
    }
    doc->arena_state = NULL;
    doc->root = NULL;
}

const pj_value_t *pj_root(const pj_doc_t *doc)
{
    return (doc != NULL) ? doc->root : NULL;
}

const pj_value_t *pj_object_get(const pj_value_t *object, const char *key)
{
    pan_size_t i;

    if (object == NULL || key == NULL || object->type != PJ_OBJECT) {
        return NULL;
    }
    for (i = 0; i < object->count; i++) {
        if (object->keys[i] != NULL && pan_strcmp(object->keys[i], key) == 0) {
            return &object->items[i];
        }
    }
    return NULL;
}

const pj_value_t *pj_array_at(const pj_value_t *array, pan_size_t index)
{
    if (array == NULL || array->type != PJ_ARRAY || index >= array->count) {
        return NULL;
    }
    return &array->items[index];
}

pan_size_t pj_count(const pj_value_t *value)
{
    if (value == NULL) {
        return 0;
    }
    if (value->type != PJ_ARRAY && value->type != PJ_OBJECT) {
        return 0;
    }
    return value->count;
}

const char *pj_get_string(const pj_value_t *value, const char *fallback)
{
    if (value == NULL || value->type != PJ_STRING) {
        return fallback;
    }
    return value->as.string;
}

double pj_get_number(const pj_value_t *value, double fallback)
{
    if (value == NULL || value->type != PJ_NUMBER) {
        return fallback;
    }
    return value->as.number;
}

int pj_get_bool(const pj_value_t *value, int fallback)
{
    if (value == NULL || value->type != PJ_BOOL) {
        return fallback;
    }
    return value->as.boolean;
}

const char *pj_type_name(pj_type_t type)
{
    switch (type) {
    case PJ_NULL:   return "null";
    case PJ_BOOL:   return "bool";
    case PJ_NUMBER: return "number";
    case PJ_STRING: return "string";
    case PJ_ARRAY:  return "array";
    case PJ_OBJECT: return "object";
    default:        return "invalid";
    }
}
