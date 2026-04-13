/**
 ******************************************************************************
 * @file    byteflow.c
 * @author  Timur Asadullin
 * @version V1.0.0
 * @date    09.04.2018
 * @brief   ByteFlow protocol implementation.
 ******************************************************************************
 */

#include "byteflow.h"

#include <string.h>

/* Internal constants --------------------------------------------------------*/

#define PACK_HEADER_SIZE (sizeof(PackHeader_t))
#define MSG_DATA_MIN_SIZE 1
#define PACK_MIN_SIZE_BASE (PACK_HEADER_SIZE + MSG_DATA_MIN_SIZE)

/* Internal types ------------------------------------------------------------*/

typedef struct BYTEFLOW_PACKED {
    uint8_t protocol_id;
    uint8_t length;
} PackHeader_t;

typedef struct BYTEFLOW_PACKED {
    uint8_t length;
    uint16_t group_addr;
    uint16_t info; // [9:0]=command, [15:10]=count
} MsgHeaderStdHeader_t;

typedef struct BYTEFLOW_PACKED {
    uint8_t length;
    uint8_t group_addr;
    uint8_t command;
    uint8_t count;
} MsgHeaderDense8Header_t;

typedef struct BYTEFLOW_PACKED {
    uint8_t length;
    uint16_t info; // [9:0]=command, [15:10]=count
} MsgHeaderStdTag_t;

typedef struct BYTEFLOW_PACKED {
    uint8_t length;
    uint8_t command;
    uint8_t count;
} MsgHeaderDense8Tag_t;

_Static_assert(sizeof(PackHeader_t) == 2u, "PackHeader_t layout mismatch");
_Static_assert(sizeof(MsgHeaderStdHeader_t) == 5u, "MsgHeaderStdHeader_t layout mismatch");
_Static_assert(sizeof(MsgHeaderDense8Header_t) == 4u,
               "MsgHeaderDense8Header_t layout mismatch");
_Static_assert(sizeof(MsgHeaderStdTag_t) == 3u, "MsgHeaderStdTag_t layout mismatch");
_Static_assert(sizeof(MsgHeaderDense8Tag_t) == 3u,
               "MsgHeaderDense8Tag_t layout mismatch");

typedef enum {
    PACKING_NEW_PACKET = 0,
    PACKING_NEW_MESSAGE,
    PACKING_SAME_MESSAGE
} PackingState_t;

/* Internal helpers ----------------------------------------------------------*/

static uint8_t resolved_protocol_id(uint8_t protocol_id) {
    return protocol_id == 0u ? BYTEFLOW_PROTOCOL_ID : protocol_id;
}

static bool protocol_is_dense8(uint8_t protocol_id) {
    return protocol_id == BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED ||
           protocol_id == BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED;
}

static bool protocol_is_supported(uint8_t protocol_id) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED:
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        return true;
    default:
        return false;
    }
}

static size_t msg_header_size(uint8_t protocol_id) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
        return sizeof(MsgHeaderStdHeader_t);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        return sizeof(MsgHeaderDense8Header_t);
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED:
        return sizeof(MsgHeaderStdTag_t);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        return sizeof(MsgHeaderDense8Tag_t);
    default:
        return 0u;
    }
}

static size_t all_header_size(uint8_t protocol_id) {
    return PACK_HEADER_SIZE + msg_header_size(protocol_id);
}

static size_t pack_min_size(uint8_t protocol_id) {
    return PACK_MIN_SIZE_BASE + msg_header_size(protocol_id);
}

static uint8_t msg_get_length(uint8_t protocol_id, void const *msg_header) {
    (void)protocol_id;
    return ((uint8_t const *)msg_header)[0];
}

static void msg_set_length(uint8_t protocol_id, void *msg_header, uint8_t length) {
    (void)protocol_id;
    ((uint8_t *)msg_header)[0] = length;
}

static uint16_t std_info_get_command(uint16_t info) {
    return (uint16_t)(info & 0x03FFu);
}

static uint16_t std_info_get_count(uint16_t info) {
    return (uint16_t)((info >> 10) & 0x003Fu);
}

static uint16_t std_info_make(uint16_t command, uint16_t count) {
    return (uint16_t)((command & 0x03FFu) | ((count & 0x003Fu) << 10));
}

static uint16_t msg_get_command(uint8_t protocol_id, void const *msg_header) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
        return std_info_get_command(((MsgHeaderStdHeader_t const *)msg_header)->info);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        return ((MsgHeaderDense8Header_t const *)msg_header)->command;
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED:
        return std_info_get_command(((MsgHeaderStdTag_t const *)msg_header)->info);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        return ((MsgHeaderDense8Tag_t const *)msg_header)->command;
    default:
        return 0u;
    }
}

static void msg_set_command(uint8_t protocol_id, void *msg_header, uint16_t command) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED: {
        MsgHeaderStdHeader_t *msg = (MsgHeaderStdHeader_t *)msg_header;
        msg->info = std_info_make(command, std_info_get_count(msg->info));
        break;
    }
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        ((MsgHeaderDense8Header_t *)msg_header)->command = (uint8_t)command;
        break;
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED: {
        MsgHeaderStdTag_t *msg = (MsgHeaderStdTag_t *)msg_header;
        msg->info = std_info_make(command, std_info_get_count(msg->info));
        break;
    }
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        ((MsgHeaderDense8Tag_t *)msg_header)->command = (uint8_t)command;
        break;
    default:
        break;
    }
}

static uint16_t msg_get_count(uint8_t protocol_id, void const *msg_header) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
        return std_info_get_count(((MsgHeaderStdHeader_t const *)msg_header)->info);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        return ((MsgHeaderDense8Header_t const *)msg_header)->count;
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED:
        return std_info_get_count(((MsgHeaderStdTag_t const *)msg_header)->info);
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        return ((MsgHeaderDense8Tag_t const *)msg_header)->count;
    default:
        return 0u;
    }
}

static void msg_set_count(uint8_t protocol_id, void *msg_header, uint16_t count) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED: {
        MsgHeaderStdHeader_t *msg = (MsgHeaderStdHeader_t *)msg_header;
        msg->info = std_info_make(std_info_get_command(msg->info), count);
        break;
    }
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        ((MsgHeaderDense8Header_t *)msg_header)->count = (uint8_t)count;
        break;
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED: {
        MsgHeaderStdTag_t *msg = (MsgHeaderStdTag_t *)msg_header;
        msg->info = std_info_make(std_info_get_command(msg->info), count);
        break;
    }
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED:
        ((MsgHeaderDense8Tag_t *)msg_header)->count = (uint8_t)count;
        break;
    default:
        break;
    }
}

static uint16_t msg_get_group_addr(uint8_t protocol_id, void const *msg_header) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
        return ((MsgHeaderStdHeader_t const *)msg_header)->group_addr;
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        return ((MsgHeaderDense8Header_t const *)msg_header)->group_addr;
    default:
        return 0u;
    }
}

static void msg_set_group_addr(uint8_t protocol_id, void *msg_header, uint16_t group_addr) {
    switch (protocol_id) {
    case BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED:
        ((MsgHeaderStdHeader_t *)msg_header)->group_addr = group_addr;
        break;
    case BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED:
        ((MsgHeaderDense8Header_t *)msg_header)->group_addr = (uint8_t)group_addr;
        break;
    default:
        break;
    }
}

static bool command_fits_protocol(uint8_t protocol_id, uint16_t command) {
    if (protocol_is_dense8(protocol_id)) {
        return command <= 0x00FFu;
    }
    return command <= 0x03FFu;
}

static uint16_t max_count_for_protocol(uint8_t protocol_id) {
    return protocol_is_dense8(protocol_id) ? 0x00FFu : 0x003Fu;
}

static void restart_buffer(ByteFlowWriter_t *self) {
    self->packing_state = (uint8_t)PACKING_NEW_PACKET;
    self->buffer_remaining_len = self->buffer_len;
    self->msg_header = NULL;
}

static bool has_space(ByteFlowWriter_t *self, size_t size_request) {
    return self->buffer_remaining_len >= size_request;
}

static bool set_field(ByteFlowWriter_t *self, ByteFlowField_t const *field) {
    uint16_t count = msg_get_count(self->protocol_id, self->msg_header);
    uint8_t *raw = (uint8_t *)self->msg_header + msg_header_size(self->protocol_id);
    uint8_t *field_start = raw + ((size_t)count * (field->tag_len + field->data_len));

    switch (field->tag_len) {
    case 0:
        break;
    case 1:
        field_start[0] = (uint8_t)(field->tag & 0xFF);
        break;
    case 2:
        memcpy(field_start, &field->tag, sizeof(uint16_t));
        break;
    default:
        return false;
    }

    memcpy(field_start + field->tag_len, field->data, field->data_len);
    return true;
}

/* Public API ----------------------------------------------------------------*/

bool ByteFlowInit(ByteFlowWriter_t *self, ByteFlowContext_t const *context) {
    if (self == NULL || context == NULL) {
        return false;
    }

    if (context->buffer == NULL || context->send == NULL) {
        return false;
    }

    self->send = context->send;
    self->buffer = context->buffer;
    self->buffer_len = context->buffer_len;
    self->group_addr = context->group_addr;
    self->protocol_id = resolved_protocol_id(context->protocol_id);
    self->buffer_remaining_len = self->buffer_len;
    self->msg_header = NULL;
    self->is_initialized = true;
    self->packing_state = (uint8_t)PACKING_NEW_PACKET;

    if (!protocol_is_supported(self->protocol_id)) {
        return false;
    }

    if (context->buffer_len < pack_min_size(self->protocol_id)) {
        return false;
    }

    if (self->protocol_id == BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED &&
        context->group_addr > 0x00FFu) {
        return false;
    }

    return true;
}

static ByteFlowResult_t add_field(ByteFlowWriter_t *self, uint16_t command,
                                ByteFlowField_t const *field) {
    if (self == NULL || !self->is_initialized || field == NULL || field->data == NULL ||
        field->data_len == 0) {
        return BYTEFLOW_INVALID;
    }

    if (field->tag_len > 2) {
        return BYTEFLOW_INVALID;
    }

    if (!command_fits_protocol(self->protocol_id, command)) {
        return BYTEFLOW_INVALID;
    }

    uint16_t field_len = (uint16_t)(field->tag_len + field->data_len);
    size_t all_headers = all_header_size(self->protocol_id);
    size_t msg_headers = msg_header_size(self->protocol_id);
    if (field_len > (self->buffer_len - all_headers)) {
        return BYTEFLOW_TOO_LARGE;
    }

    while (true) {
        switch ((PackingState_t)self->packing_state) {
        case PACKING_NEW_PACKET: {
            if (!has_space(self, all_headers + field_len)) {
                return BYTEFLOW_FULL;
            }

            self->buffer_remaining_len = self->buffer_len;

            PackHeader_t *pack = (PackHeader_t *)self->buffer;
            pack->protocol_id = self->protocol_id;
            pack->length = PACK_HEADER_SIZE;
            self->buffer_remaining_len -= PACK_HEADER_SIZE;

            self->msg_header = (uint8_t *)pack + PACK_HEADER_SIZE;

            self->packing_state = (uint8_t)PACKING_NEW_MESSAGE;
            break;
        }
        case PACKING_NEW_MESSAGE: {
            size_t required_len = msg_headers + field_len;

            if (!has_space(self, required_len)) {
                return BYTEFLOW_FULL;
            }

            void *msg = (void *)self->msg_header;
            memset(msg, 0, msg_headers);
            msg_set_length(self->protocol_id, msg, 0);
            msg_set_group_addr(self->protocol_id, msg, self->group_addr);
            msg_set_count(self->protocol_id, msg, 0);

            if (required_len > 0x00FFu) {
                return BYTEFLOW_TOO_LARGE;
            }

            if (!set_field(self, field)) {
                restart_buffer(self);
                return BYTEFLOW_INVALID;
            }

            PackHeader_t *pack = (PackHeader_t *)self->buffer;
            pack->length += (uint8_t)required_len;
            msg_set_length(self->protocol_id, msg, (uint8_t)required_len);
            msg_set_command(self->protocol_id, msg, command);
            msg_set_count(self->protocol_id, msg,
                          (uint16_t)(msg_get_count(self->protocol_id, msg) + 1u));
            self->buffer_remaining_len -= required_len;

            self->packing_state = (uint8_t)PACKING_SAME_MESSAGE;
            return BYTEFLOW_OK;
        }
        case PACKING_SAME_MESSAGE: {
            void *msg = (void *)self->msg_header;
            if (msg_get_command(self->protocol_id, msg) != command) {
                self->msg_header =
                    (uint8_t *)self->msg_header + msg_get_length(self->protocol_id, msg);
                self->packing_state = (uint8_t)PACKING_NEW_MESSAGE;
                break;
            }

            uint16_t count = msg_get_count(self->protocol_id, msg);
            if (count == 0) {
                return BYTEFLOW_INVALID;
            }
            if (count >= max_count_for_protocol(self->protocol_id)) {
                return BYTEFLOW_TOO_LARGE;
            }

            size_t msg_len = msg_get_length(self->protocol_id, msg);
            size_t current_field_len = (msg_len - msg_headers) / count;
            if (current_field_len != field_len) {
                return BYTEFLOW_INVALID;
            }

            if ((msg_len + field_len) > 0x00FFu) {
                return BYTEFLOW_TOO_LARGE;
            }

            if (!has_space(self, field_len)) {
                return BYTEFLOW_FULL;
            }

            if (!set_field(self, field)) {
                return BYTEFLOW_INVALID;
            }

            PackHeader_t *pack = (PackHeader_t *)self->buffer;
            pack->length += field_len;
            msg_set_length(self->protocol_id, msg,
                           (uint8_t)(msg_get_length(self->protocol_id, msg) + field_len));
            msg_set_count(self->protocol_id, msg,
                          (uint16_t)(msg_get_count(self->protocol_id, msg) + 1u));
            self->buffer_remaining_len -= field_len;

            return BYTEFLOW_OK;
        }
        default:
            break;
        }
    }

    return BYTEFLOW_OK;
}

ByteFlowResult_t ByteFlowAddField(ByteFlowWriter_t *self, uint16_t command,
                                ByteFlowField_t const *field) {
    return add_field(self, command, field);
}

ByteFlowResult_t ByteFlowAdd(ByteFlowWriter_t *self, uint16_t command, void const *data,
                           uint16_t data_len) {
    ByteFlowField_t field = {
        .tag = 0,
        .tag_len = 0,
        .data_len = data_len,
        .data = data,
    };
    return add_field(self, command, &field);
}

ByteFlowResult_t ByteFlowAddTag8(ByteFlowWriter_t *self, uint16_t command, uint8_t tag,
                               void const *data, uint16_t data_len) {
    ByteFlowField_t field = {
        .tag = tag,
        .tag_len = 1,
        .data_len = data_len,
        .data = data,
    };
    return add_field(self, command, &field);
}

ByteFlowResult_t ByteFlowAddTag16(ByteFlowWriter_t *self, uint16_t command, uint16_t tag,
                                void const *data, uint16_t data_len) {
    ByteFlowField_t field = {
        .tag = tag,
        .tag_len = 2,
        .data_len = data_len,
        .data = data,
    };
    return add_field(self, command, &field);
}

bool ByteFlowCanFit(ByteFlowWriter_t const *self, uint16_t field_len) {
    if (self == NULL || !self->is_initialized || field_len == 0) {
        return false;
    }

    if (field_len > (self->buffer_len - all_header_size(self->protocol_id))) {
        return false;
    }

    switch ((PackingState_t)self->packing_state) {
    case PACKING_NEW_PACKET:
        return self->buffer_remaining_len >= (all_header_size(self->protocol_id) + field_len);
    case PACKING_NEW_MESSAGE:
    case PACKING_SAME_MESSAGE:
        return self->buffer_remaining_len >= field_len;
    default:
        return false;
    }
}

ByteFlowResult_t ByteFlowTryAdd(ByteFlowWriter_t *self, uint16_t command, void const *data,
                              uint16_t data_len) {
    ByteFlowResult_t res = ByteFlowAdd(self, command, data, data_len);
    if (res != BYTEFLOW_FULL) {
        return res;
    }

    ByteFlowSendPacket(self);
    return ByteFlowAdd(self, command, data, data_len);
}

ByteFlowResult_t ByteFlowTryAddTag8(ByteFlowWriter_t *self, uint16_t command, uint8_t tag,
                                  void const *data, uint16_t data_len) {
    ByteFlowResult_t res = ByteFlowAddTag8(self, command, tag, data, data_len);
    if (res != BYTEFLOW_FULL) {
        return res;
    }

    ByteFlowSendPacket(self);
    return ByteFlowAddTag8(self, command, tag, data, data_len);
}

ByteFlowResult_t ByteFlowTryAddTag16(ByteFlowWriter_t *self, uint16_t command, uint16_t tag,
                                   void const *data, uint16_t data_len) {
    ByteFlowResult_t res = ByteFlowAddTag16(self, command, tag, data, data_len);
    if (res != BYTEFLOW_FULL) {
        return res;
    }

    ByteFlowSendPacket(self);
    return ByteFlowAddTag16(self, command, tag, data, data_len);
}

void ByteFlowSendPacket(ByteFlowWriter_t *self) {
    if (self == NULL || !self->is_initialized) {
        return;
    }

    PackHeader_t *pack = (PackHeader_t *)self->buffer;
    self->send(self->buffer, pack->length);
    restart_buffer(self);
}

ByteFlowIterator_t ByteFlowParse(uint8_t const *data, size_t data_len) {
    ByteFlowIterator_t iter = {0};

    if (data == NULL || data_len < PACK_MIN_SIZE_BASE) {
        iter.valid = false;
        return iter;
    }

    iter.data = data;
    iter.data_len = data_len;
    iter.remaining_len = data_len;

    PackHeader_t const *pack = (PackHeader_t const *)data;
    iter.protocol_id = pack->protocol_id;
    if (!protocol_is_supported(iter.protocol_id)) {
        iter.valid = false;
        return iter;
    }

    size_t pack_len = pack->length;
    if (pack_len < pack_min_size(iter.protocol_id) || pack_len > data_len) {
        iter.valid = false;
        return iter;
    }

    iter.remaining_len = pack_len;
    iter.msg_ptr = data + PACK_HEADER_SIZE;
    iter.valid = true;

    return iter;
}

bool ByteFlowIterHasNext(ByteFlowIterator_t *iter) {
    if (iter == NULL || !iter->valid || iter->remaining_len <= PACK_HEADER_SIZE) {
        return false;
    }
    return true;
}

ByteFlowMessage_t ByteFlowIterNext(ByteFlowIterator_t *iter) {
    ByteFlowMessage_t msg = {0};

    if (iter == NULL || !iter->valid || iter->remaining_len <= PACK_HEADER_SIZE) {
        iter->valid = false;
        return msg;
    }

    size_t hdr_size = msg_header_size(iter->protocol_id);
    void const *hdr = (void const *)iter->msg_ptr;
    size_t msg_len = msg_get_length(iter->protocol_id, hdr);

    if (msg_len < (hdr_size + MSG_DATA_MIN_SIZE) || msg_len > iter->remaining_len) {
        iter->valid = false;
        return msg;
    }

    uint16_t count = msg_get_count(iter->protocol_id, hdr);
    if (count == 0) {
        iter->valid = false;
        return msg;
    }

    size_t payload_len = msg_len - hdr_size;
    if ((payload_len % count) != 0) {
        iter->valid = false;
        return msg;
    }

    msg.protocol_id = iter->protocol_id;
    msg.group_addr = msg_get_group_addr(iter->protocol_id, hdr);
    msg.command = msg_get_command(iter->protocol_id, hdr);
    msg.count = count;
    msg.field_len = (uint16_t)(payload_len / count);
    msg.data = (uint8_t const *)iter->msg_ptr + hdr_size;

    iter->remaining_len -= msg_len;
    if (iter->remaining_len > PACK_HEADER_SIZE) {
        iter->msg_ptr = iter->msg_ptr + msg_len;
    } else {
        iter->valid = false;
    }

    return msg;
}
