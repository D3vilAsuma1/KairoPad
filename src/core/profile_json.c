#include "kairopad/profile_json.h"

#include "kairopad/input.h"

#include <stdint.h>
#include <string.h>

#define JSON_KEY_CAP 32u
#define PROFILE_KEY_MAX 31u
#define JSON_SCHEMA_VERSION 3u

typedef struct JsonCursor {
    const char *data;
    size_t length;
    size_t position;
} JsonCursor;

typedef struct ParsedGameMetadata {
    char game_id[KP_GAME_TITLE_ID_CAP + 16u];
    char title_id[KP_GAME_TITLE_ID_CAP];
    char game_name[KP_PROFILE_NAME_CAP];
    uint32_t app_id;
    uint8_t title_id_is_null;
    uint8_t app_id_is_null;
} ParsedGameMetadata;

static void skip_whitespace(JsonCursor *cursor)
{
    while (cursor->position < cursor->length) {
        char c = cursor->data[cursor->position];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
            break;
        ++cursor->position;
    }
}

static int consume(JsonCursor *cursor, char expected)
{
    skip_whitespace(cursor);
    if (cursor->position >= cursor->length ||
        cursor->data[cursor->position] != expected)
        return 0;
    ++cursor->position;
    return 1;
}

static int append_byte(char *output, size_t capacity,
                       size_t *written, unsigned char byte)
{
    if (byte < 0x20u || byte == 0x7fu || *written + 1u >= capacity)
        return 0;
    output[*written] = (char)byte;
    ++(*written);
    return 1;
}

static int append_codepoint(char *output, size_t capacity,
                            size_t *written, uint32_t cp)
{
    if (cp == 0u || cp < 0x20u || cp == 0x7fu)
        return 0;

    if (cp <= 0x7fu)
        return append_byte(output, capacity, written, (unsigned char)cp);

    if (cp <= 0x7ffu) {
        return append_byte(output, capacity, written,
                           (unsigned char)(0xc0u | (cp >> 6))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | (cp & 0x3fu)));
    }

    if (cp <= 0xffffu) {
        if (cp >= 0xd800u && cp <= 0xdfffu)
            return 0;
        return append_byte(output, capacity, written,
                           (unsigned char)(0xe0u | (cp >> 12))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | ((cp >> 6) & 0x3fu))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | (cp & 0x3fu)));
    }

    if (cp <= 0x10ffffu) {
        return append_byte(output, capacity, written,
                           (unsigned char)(0xf0u | (cp >> 18))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | ((cp >> 12) & 0x3fu))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | ((cp >> 6) & 0x3fu))) &&
               append_byte(output, capacity, written,
                           (unsigned char)(0x80u | (cp & 0x3fu)));
    }
    return 0;
}

static int parse_hex_digit(char c, uint32_t *value)
{
    if (c >= '0' && c <= '9') {
        *value = (uint32_t)(c - '0');
        return 1;
    }
    if (c >= 'a' && c <= 'f') {
        *value = (uint32_t)(c - 'a' + 10);
        return 1;
    }
    if (c >= 'A' && c <= 'F') {
        *value = (uint32_t)(c - 'A' + 10);
        return 1;
    }
    return 0;
}

static int read_hex4(JsonCursor *cursor, uint32_t *value)
{
    uint32_t result = 0u;
    unsigned int i;

    if (cursor->length - cursor->position < 4u)
        return 0;
    for (i = 0u; i < 4u; ++i) {
        uint32_t digit;
        if (!parse_hex_digit(cursor->data[cursor->position++], &digit))
            return 0;
        result = (result << 4) | digit;
    }
    *value = result;
    return 1;
}

/* Validate and copy one raw UTF-8 scalar from the JSON byte stream. */
static int copy_raw_utf8(JsonCursor *cursor, char *output,
                         size_t capacity, size_t *written)
{
    unsigned char first = (unsigned char)cursor->data[cursor->position];
    size_t count;
    unsigned char second;
    size_t i;

    if (first < 0x80u) {
        ++cursor->position;
        return append_byte(output, capacity, written, first);
    }

    if (first >= 0xc2u && first <= 0xdfu)
        count = 2u;
    else if (first >= 0xe0u && first <= 0xefu)
        count = 3u;
    else if (first >= 0xf0u && first <= 0xf4u)
        count = 4u;
    else
        return 0;

    if (cursor->length - cursor->position < count)
        return 0;

    second = (unsigned char)cursor->data[cursor->position + 1u];
    if ((second & 0xc0u) != 0x80u)
        return 0;
    if ((first == 0xe0u && second < 0xa0u) ||
        (first == 0xedu && second >= 0xa0u) ||
        (first == 0xf0u && second < 0x90u) ||
        (first == 0xf4u && second >= 0x90u))
        return 0;

    for (i = 1u; i < count; ++i) {
        unsigned char byte = (unsigned char)cursor->data[cursor->position + i];
        if ((byte & 0xc0u) != 0x80u)
            return 0;
    }

    if (*written + count >= capacity)
        return 0;
    for (i = 0u; i < count; ++i)
        output[(*written)++] = cursor->data[cursor->position++];
    return 1;
}

static int parse_json_string(JsonCursor *cursor, char *output,
                             size_t capacity)
{
    size_t written = 0u;

    if (output == NULL || capacity == 0u || !consume(cursor, '"'))
        return 0;

    while (cursor->position < cursor->length) {
        unsigned char c = (unsigned char)cursor->data[cursor->position];

        if (c == '"') {
            ++cursor->position;
            output[written] = '\0';
            return 1;
        }

        if (c == '\\') {
            uint32_t cp;
            ++cursor->position;
            if (cursor->position >= cursor->length)
                return 0;
            c = (unsigned char)cursor->data[cursor->position++];
            switch (c) {
                case '"': if (!append_byte(output, capacity, &written, '"')) return 0; break;
                case '\\': if (!append_byte(output, capacity, &written, '\\')) return 0; break;
                case '/': if (!append_byte(output, capacity, &written, '/')) return 0; break;
                case 'b': if (!append_byte(output, capacity, &written, '\b')) return 0; break;
                case 'f': if (!append_byte(output, capacity, &written, '\f')) return 0; break;
                case 'n': if (!append_byte(output, capacity, &written, '\n')) return 0; break;
                case 'r': if (!append_byte(output, capacity, &written, '\r')) return 0; break;
                case 't': if (!append_byte(output, capacity, &written, '\t')) return 0; break;
                case 'u':
                    if (!read_hex4(cursor, &cp))
                        return 0;
                    if (cp >= 0xd800u && cp <= 0xdbffu) {
                        uint32_t low;
                        if (cursor->length - cursor->position < 6u ||
                            cursor->data[cursor->position] != '\\' ||
                            cursor->data[cursor->position + 1u] != 'u')
                            return 0;
                        cursor->position += 2u;
                        if (!read_hex4(cursor, &low) ||
                            low < 0xdc00u || low > 0xdfffu)
                            return 0;
                        cp = 0x10000u + ((cp - 0xd800u) << 10) +
                             (low - 0xdc00u);
                    } else if (cp >= 0xdc00u && cp <= 0xdfffu) {
                        return 0;
                    }
                    if (!append_codepoint(output, capacity, &written, cp))
                        return 0;
                    break;
                default:
                    return 0;
            }
            continue;
        }

        if (c < 0x20u || c == 0x7fu)
            return 0;
        if (!copy_raw_utf8(cursor, output, capacity, &written))
            return 0;
    }
    return 0;
}

static int parse_object_field(JsonCursor *cursor, int *first,
                              char *key, size_t key_capacity)
{
    skip_whitespace(cursor);
    if (*first) {
        *first = 0;
        if (cursor->position < cursor->length &&
            cursor->data[cursor->position] == '}') {
            ++cursor->position;
            return 0;
        }
    } else {
        if (cursor->position < cursor->length &&
            cursor->data[cursor->position] == '}') {
            ++cursor->position;
            return 0;
        }
        if (!consume(cursor, ','))
            return -1;
        skip_whitespace(cursor);
        if (cursor->position < cursor->length &&
            cursor->data[cursor->position] == '}')
            return -1; /* Trailing comma. */
    }

    if (!parse_json_string(cursor, key, key_capacity) ||
        !consume(cursor, ':'))
        return -1;
    return 1;
}

static int parse_unsigned(JsonCursor *cursor, uint32_t *value)
{
    uint32_t result = 0u;
    size_t start;

    skip_whitespace(cursor);
    start = cursor->position;
    if (start >= cursor->length ||
        cursor->data[start] < '0' || cursor->data[start] > '9')
        return 0;

    if (cursor->data[start] == '0') {
        ++cursor->position;
        if (cursor->position < cursor->length &&
            cursor->data[cursor->position] >= '0' &&
            cursor->data[cursor->position] <= '9')
            return 0; /* JSON forbids leading zeroes. */
        *value = 0u;
        return 1;
    }

    while (cursor->position < cursor->length) {
        char c = cursor->data[cursor->position];
        uint32_t digit;
        if (c < '0' || c > '9')
            break;
        digit = (uint32_t)(c - '0');
        if (result > (UINT32_MAX - digit) / 10u)
            return 0;
        result = result * 10u + digit;
        ++cursor->position;
    }
    *value = result;
    return 1;
}

static int parse_boolean(JsonCursor *cursor, uint8_t *value)
{
    skip_whitespace(cursor);
    if (cursor->length - cursor->position >= 4u &&
        memcmp(cursor->data + cursor->position, "true", 4u) == 0) {
        cursor->position += 4u;
        *value = 1u;
        return 1;
    }
    if (cursor->length - cursor->position >= 5u &&
        memcmp(cursor->data + cursor->position, "false", 5u) == 0) {
        cursor->position += 5u;
        *value = 0u;
        return 1;
    }
    return 0;
}

static int parse_null(JsonCursor *cursor)
{
    skip_whitespace(cursor);
    if (cursor->length - cursor->position < 4u ||
        memcmp(cursor->data + cursor->position, "null", 4u) != 0)
        return 0;
    cursor->position += 4u;
    return 1;
}

static int parse_hex_string(JsonCursor *cursor, uint32_t *value)
{
    char text[12];
    size_t length;
    size_t i;
    uint32_t result = 0u;

    if (!parse_json_string(cursor, text, sizeof(text)))
        return 0;
    length = strlen(text);
    if (length < 3u || length > 10u || text[0] != '0' ||
        (text[1] != 'x' && text[1] != 'X'))
        return 0;

    for (i = 2u; i < length; ++i) {
        uint32_t digit;
        if (!parse_hex_digit(text[i], &digit))
            return 0;
        if (result > (UINT32_MAX - digit) / 16u)
            return 0;
        result = (result << 4) | digit;
    }
    *value = result;
    return 1;
}

static int valid_title_id_text(const char *text, size_t capacity)
{
    size_t length = 0u;
    size_t i;

    while (length < capacity && text[length] != '\0')
        ++length;
    if (length == capacity || length < 4u || length >= KP_GAME_TITLE_ID_CAP)
        return 0;

    for (i = 0u; i < length; ++i) {
        char c = text[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
            return 0;
    }
    return 1;
}

static int valid_profile_id_text(const char *text)
{
    size_t length = strlen(text);
    size_t i;

    if (length == 0u || length > PROFILE_KEY_MAX)
        return 0;
    for (i = 0u; i < length; ++i) {
        char c = text[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-'))
            return 0;
    }
    return 1;
}

static int app_game_id_matches(const char *game_id, uint32_t app_id)
{
    char expected[16];
    static const char hex[] = "0123456789ABCDEF";
    uint32_t value = app_id;
    int i;

    memcpy(expected, "APP_00000000", sizeof("APP_00000000"));
    for (i = 11; i >= 4; --i) {
        expected[i] = hex[value & 0x0fu];
        value >>= 4;
    }
    expected[12] = '\0';
    return strcmp(game_id, expected) == 0;
}

static int parse_game_object(JsonCursor *cursor, ParsedGameMetadata *game)
{
    char key[JSON_KEY_CAP];
    int first = 1;
    int field;
    unsigned int seen = 0u;

    if (!consume(cursor, '{'))
        return 0;
    while ((field = parse_object_field(cursor, &first, key, sizeof(key))) > 0) {
        if (strcmp(key, "game_id") == 0) {
            if ((seen & 1u) != 0u || !parse_json_string(cursor, game->game_id,
                                                        sizeof(game->game_id)))
                return 0;
            seen |= 1u;
        } else if (strcmp(key, "title_id") == 0) {
            if ((seen & 2u) != 0u)
                return 0;
            if (parse_null(cursor)) {
                game->title_id_is_null = 1u;
                game->title_id[0] = '\0';
            } else if (parse_json_string(cursor, game->title_id,
                                         sizeof(game->title_id))) {
                game->title_id_is_null = 0u;
                if (!valid_title_id_text(game->title_id, sizeof(game->title_id)))
                    return 0;
            } else {
                return 0;
            }
            seen |= 2u;
        } else if (strcmp(key, "app_id") == 0) {
            if ((seen & 4u) != 0u)
                return 0;
            if (parse_null(cursor)) {
                game->app_id_is_null = 1u;
                game->app_id = 0u;
            } else if (parse_hex_string(cursor, &game->app_id)) {
                game->app_id_is_null = 0u;
            } else {
                return 0;
            }
            seen |= 4u;
        } else if (strcmp(key, "game_name") == 0) {
            if ((seen & 8u) != 0u ||
                !parse_json_string(cursor, game->game_name,
                                   sizeof(game->game_name)) ||
                game->game_name[0] == '\0')
                return 0;
            seen |= 8u;
        } else {
            return 0;
        }
    }
    if (field < 0)
        return 0;
    return seen == 15u;
}

static int game_metadata_matches(const ParsedGameMetadata *metadata,
                                 const KpDetectedGame *expected)
{
    if (expected == NULL || expected->running == 0u) {
        return strcmp(metadata->game_id, "*") == 0 &&
               metadata->title_id_is_null != 0u &&
               metadata->app_id_is_null != 0u;
    }

    if (expected->running != 1u || expected->app_id == KP_GAME_APP_ID_NONE)
        return 0;
    if (expected->title_id[0] != '\0' &&
        !valid_title_id_text(expected->title_id, sizeof(expected->title_id)))
        return 0;

    if (metadata->title_id_is_null == 0u &&
        strcmp(metadata->title_id, expected->title_id) != 0)
        return 0;
    if (metadata->app_id_is_null == 0u &&
        metadata->app_id != expected->app_id)
        return 0;

    if (expected->title_id[0] != '\0') {
        if (metadata->title_id_is_null != 0u ||
            strcmp(metadata->game_id, expected->title_id) != 0)
            return 0;
    } else {
        if (metadata->title_id_is_null == 0u ||
            metadata->app_id_is_null != 0u ||
            metadata->app_id != expected->app_id ||
            !app_game_id_matches(metadata->game_id, expected->app_id))
            return 0;
    }

    /* A game-specific profile must carry at least one independently checked
     * identity field, and all supplied fields must agree with the observer. */
    return metadata->title_id_is_null == 0u ||
           metadata->app_id_is_null == 0u;
}

static int parse_movement_object(JsonCursor *cursor, KpProfile *profile)
{
    char key[JSON_KEY_CAP];
    int first = 1;
    int field;
    unsigned int seen = 0u;
    uint32_t value;

    if (!consume(cursor, '{'))
        return 0;
    while ((field = parse_object_field(cursor, &first, key, sizeof(key))) > 0) {
        if (strcmp(key, "forward_hid") == 0) {
            if ((seen & 1u) != 0u || !parse_hex_string(cursor, &value) ||
                value > UINT16_MAX) return 0;
            profile->move_forward = (uint16_t)value; seen |= 1u;
        } else if (strcmp(key, "backward_hid") == 0) {
            if ((seen & 2u) != 0u || !parse_hex_string(cursor, &value) ||
                value > UINT16_MAX) return 0;
            profile->move_backward = (uint16_t)value; seen |= 2u;
        } else if (strcmp(key, "left_hid") == 0) {
            if ((seen & 4u) != 0u || !parse_hex_string(cursor, &value) ||
                value > UINT16_MAX) return 0;
            profile->move_left = (uint16_t)value; seen |= 4u;
        } else if (strcmp(key, "right_hid") == 0) {
            if ((seen & 8u) != 0u || !parse_hex_string(cursor, &value) ||
                value > UINT16_MAX) return 0;
            profile->move_right = (uint16_t)value; seen |= 8u;
        } else if (strcmp(key, "diagonal_normalization") == 0) {
            if ((seen & 16u) != 0u ||
                !parse_boolean(cursor, &profile->normalize_diagonal)) return 0;
            seen |= 16u;
        } else {
            return 0;
        }
    }
    if (field < 0)
        return 0;
    return seen == 31u;
}

static int parse_aim_object(JsonCursor *cursor, KpProfile *profile)
{
    char key[JSON_KEY_CAP];
    char source[24];
    int first = 1;
    int field;
    unsigned int seen = 0u;
    uint32_t sensitivity;

    if (!consume(cursor, '{'))
        return 0;
    source[0] = '\0';
    while ((field = parse_object_field(cursor, &first, key, sizeof(key))) > 0) {
        if (strcmp(key, "source") == 0) {
            if ((seen & 1u) != 0u || !parse_json_string(cursor, source,
                                                        sizeof(source))) return 0;
            seen |= 1u;
        } else if (strcmp(key, "invert_y") == 0) {
            if ((seen & 2u) != 0u || !parse_boolean(cursor, &profile->invert_mouse_y))
                return 0;
            seen |= 2u;
        } else if (strcmp(key, "sensitivity_q8") == 0) {
            if ((seen & 4u) != 0u || !parse_unsigned(cursor, &sensitivity) ||
                sensitivity > KP_PROFILE_JSON_MAX_SENSITIVITY_Q8)
                return 0;
            profile->mouse_sensitivity_q8 = sensitivity;
            seen |= 4u;
        } else {
            return 0;
        }
    }
    if (field < 0 || seen != 7u)
        return 0;
    return strcmp(source, "mouse_delta") == 0;
}

static int map_action(const char *name, uint8_t *action)
{
    static const struct ActionName {
        const char *name;
        uint8_t value;
    } actions[] = {
        {"cross", KP_ACTION_CROSS}, {"circle", KP_ACTION_CIRCLE},
        {"square", KP_ACTION_SQUARE}, {"triangle", KP_ACTION_TRIANGLE},
        {"l1", KP_ACTION_L1}, {"r1", KP_ACTION_R1},
        {"l2", KP_ACTION_L2}, {"r2", KP_ACTION_R2},
        {"l3", KP_ACTION_L3}, {"r3", KP_ACTION_R3},
        {"options", KP_ACTION_OPTIONS}, {"touchpad", KP_ACTION_TOUCHPAD},
        {"dpad_up", KP_ACTION_DPAD_UP}, {"dpad_down", KP_ACTION_DPAD_DOWN},
        {"dpad_left", KP_ACTION_DPAD_LEFT}, {"dpad_right", KP_ACTION_DPAD_RIGHT}
    };
    size_t i;
    for (i = 0u; i < sizeof(actions) / sizeof(actions[0]); ++i) {
        if (strcmp(name, actions[i].name) == 0) {
            *action = actions[i].value;
            return 1;
        }
    }
    return 0;
}

static int parse_hex_string_value(const char *text, uint32_t *value);

static int parse_binding(JsonCursor *cursor, KpDigitalBinding *binding)
{
    char key[JSON_KEY_CAP];
    char source[24] = "";
    char action_name[24] = "";
    char hid_text[12] = "";
    char button[16] = "";
    char direction[16] = "";
    int first = 1;
    int field;
    unsigned int seen = 0u;
    uint32_t value;

    if (!consume(cursor, '{'))
        return 0;
    while ((field = parse_object_field(cursor, &first, key, sizeof(key))) > 0) {
        if (strcmp(key, "source") == 0) {
            if ((seen & 1u) != 0u || !parse_json_string(cursor, source,
                                                        sizeof(source))) return 0;
            seen |= 1u;
        } else if (strcmp(key, "action") == 0) {
            if ((seen & 2u) != 0u || !parse_json_string(cursor, action_name,
                                                        sizeof(action_name))) return 0;
            seen |= 2u;
        } else if (strcmp(key, "hid") == 0) {
            if ((seen & 4u) != 0u || !parse_json_string(cursor, hid_text,
                                                        sizeof(hid_text))) return 0;
            seen |= 4u;
        } else if (strcmp(key, "button") == 0) {
            if ((seen & 8u) != 0u || !parse_json_string(cursor, button,
                                                        sizeof(button))) return 0;
            seen |= 8u;
        } else if (strcmp(key, "direction") == 0) {
            if ((seen & 16u) != 0u || !parse_json_string(cursor, direction,
                                                         sizeof(direction))) return 0;
            seen |= 16u;
        } else {
            return 0;
        }
    }
    if (field < 0 || (seen & 3u) != 3u || !map_action(action_name, &binding->action))
        return 0;

    if (strcmp(source, "keyboard") == 0) {
        if (seen != 7u || !parse_hex_string_value(hid_text, &value) ||
            value > UINT16_MAX)
            return 0;
        binding->source = KP_BIND_KEYBOARD;
        binding->code = (uint16_t)value;
        return 1;
    }

    if (strcmp(source, "mouse_button") == 0) {
        if (seen != 11u)
            return 0;
        binding->source = KP_BIND_MOUSE_BUTTON;
        if (strcmp(button, "left") == 0)
            binding->code = KP_MOUSE_BUTTON_LEFT;
        else if (strcmp(button, "right") == 0)
            binding->code = KP_MOUSE_BUTTON_RIGHT;
        else if (strcmp(button, "middle") == 0)
            binding->code = KP_MOUSE_BUTTON_MIDDLE;
        else
            return 0;
        return 1;
    }

    if (strcmp(source, "mouse_wheel") == 0) {
        if (seen != 19u)
            return 0;
        binding->source = KP_BIND_MOUSE_WHEEL;
        if (strcmp(direction, "any") == 0)
            binding->code = KP_WHEEL_ANY;
        else if (strcmp(direction, "up") == 0)
            binding->code = KP_WHEEL_UP;
        else if (strcmp(direction, "down") == 0)
            binding->code = KP_WHEEL_DOWN;
        else
            return 0;
        return 1;
    }

    return 0;
}

/* The binding parser also accepts an already-decoded HID string. */
static int parse_hex_string_value(const char *text, uint32_t *value)
{
    size_t length = strlen(text);
    size_t i;
    uint32_t result = 0u;

    if (length < 3u || length > 10u || text[0] != '0' ||
        (text[1] != 'x' && text[1] != 'X'))
        return 0;
    for (i = 2u; i < length; ++i) {
        uint32_t digit;
        if (!parse_hex_digit(text[i], &digit) ||
            result > (UINT32_MAX - digit) / 16u)
            return 0;
        result = (result << 4) | digit;
    }
    *value = result;
    return 1;
}

static int parse_bindings_array(JsonCursor *cursor, KpProfile *profile)
{
    if (!consume(cursor, '['))
        return 0;
    skip_whitespace(cursor);
    if (cursor->position < cursor->length &&
        cursor->data[cursor->position] == ']') {
        ++cursor->position;
        profile->binding_count = 0u;
        return 1;
    }

    for (;;) {
        if (profile->binding_count >= KP_PROFILE_MAX_BINDINGS)
            return 0;
        if (!parse_binding(cursor,
                           &profile->bindings[profile->binding_count]))
            return 0;
        ++profile->binding_count;
        skip_whitespace(cursor);
        if (cursor->position >= cursor->length)
            return 0;
        if (cursor->data[cursor->position] == ']') {
            ++cursor->position;
            return 1;
        }
        if (cursor->data[cursor->position] != ',')
            return 0;
        ++cursor->position;
        skip_whitespace(cursor);
        if (cursor->position < cursor->length &&
            cursor->data[cursor->position] == ']')
            return 0; /* Trailing comma. */
    }
}

KpProfileJsonResult kp_profile_json_decode(const char *json,
                                           size_t json_size,
                                           const KpDetectedGame *expected_game,
                                           KpLoadedProfile *out)
{
    JsonCursor cursor;
    KpLoadedProfile candidate;
    ParsedGameMetadata game_metadata;
    char key[JSON_KEY_CAP];
    uint32_t schema_version;
    int first = 1;
    int field;
    unsigned int seen = 0u;

    if (json == NULL || out == NULL || json_size == 0u)
        return KP_PROFILE_JSON_ERROR_ARGUMENT;
    memset(out, 0, sizeof(*out));
    if (json_size > KP_PROFILE_JSON_MAX_BYTES)
        return KP_PROFILE_JSON_ERROR_TOO_LARGE;

    memset(&candidate, 0, sizeof(candidate));
    memset(&game_metadata, 0, sizeof(game_metadata));
    game_metadata.title_id_is_null = 1u;
    game_metadata.app_id_is_null = 1u;
    cursor.data = json;
    cursor.length = json_size;
    cursor.position = 0u;

    if (!consume(&cursor, '{'))
        return KP_PROFILE_JSON_ERROR_SYNTAX;

    while ((field = parse_object_field(&cursor, &first, key, sizeof(key))) > 0) {
        if (strcmp(key, "schema_version") == 0) {
            if ((seen & 1u) != 0u || !parse_unsigned(&cursor, &schema_version))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 1u;
        } else if (strcmp(key, "profile") == 0) {
            if ((seen & 2u) != 0u ||
                !parse_json_string(&cursor, candidate.profile_id,
                                   sizeof(candidate.profile_id)))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 2u;
        } else if (strcmp(key, "display_name") == 0) {
            if ((seen & 4u) != 0u ||
                !parse_json_string(&cursor, candidate.display_name,
                                   sizeof(candidate.display_name)))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 4u;
        } else if (strcmp(key, "game") == 0) {
            if ((seen & 8u) != 0u || !parse_game_object(&cursor, &game_metadata))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 8u;
        } else if (strcmp(key, "movement") == 0) {
            if ((seen & 16u) != 0u ||
                !parse_movement_object(&cursor, &candidate.profile))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 16u;
        } else if (strcmp(key, "aim") == 0) {
            if ((seen & 32u) != 0u ||
                !parse_aim_object(&cursor, &candidate.profile))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 32u;
        } else if (strcmp(key, "bindings") == 0) {
            if ((seen & 64u) != 0u ||
                !parse_bindings_array(&cursor, &candidate.profile))
                return KP_PROFILE_JSON_ERROR_SCHEMA;
            seen |= 64u;
        } else {
            return KP_PROFILE_JSON_ERROR_SCHEMA;
        }
    }

    if (field < 0)
        return KP_PROFILE_JSON_ERROR_SYNTAX;
    skip_whitespace(&cursor);
    if (cursor.position != cursor.length || (seen != 127u))
        return KP_PROFILE_JSON_ERROR_SCHEMA;
    if (schema_version != JSON_SCHEMA_VERSION)
        return KP_PROFILE_JSON_ERROR_SCHEMA;
    if (!valid_profile_id_text(candidate.profile_id) ||
        candidate.display_name[0] == '\0')
        return KP_PROFILE_JSON_ERROR_SCHEMA;
    if (!game_metadata_matches(&game_metadata, expected_game))
        return KP_PROFILE_JSON_ERROR_GAME_MISMATCH;

    candidate.profile.id = candidate.profile_id;
    candidate.profile.display_name = candidate.display_name;
    if (kp_profile_validate(&candidate.profile) != KP_PROFILE_OK)
        return KP_PROFILE_JSON_ERROR_PROFILE;

    *out = candidate;
    out->profile.id = out->profile_id;
    out->profile.display_name = out->display_name;
    out->source = 0;
    return KP_PROFILE_JSON_OK;
}
