/**
 ******************************************************************************
 * @file    byteflow.h
 * @author  Timur Asadullin
 * @version V1.0.0
 * @date    09.04.2018
 * @brief   ByteFlow protocol public API.
 ******************************************************************************
 */

#ifndef BYTEFLOW_BYTEFLOW_H_
#define BYTEFLOW_BYTEFLOW_H_

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// #include "cmsis_compiler.h"

#define BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED    0x01u
#define BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_HEADER_ROUTED 0x02u
#define BYTEFLOW_PROTOCOL_ID_BF1_STD_TAG_ROUTED       0x03u
#define BYTEFLOW_PROTOCOL_ID_BF1_DENSE8_TAG_ROUTED    0x04u

/* Backward-compatible alias for the currently implemented default profile. */
#define BYTEFLOW_PROTOCOL_ID BYTEFLOW_PROTOCOL_ID_BF1_STD_HEADER_ROUTED

#ifndef BYTEFLOW_PACKED
#if defined(__PACKED)
#define BYTEFLOW_PACKED __PACKED
#elif defined(__clang__) || defined(__GNUC__)
#define BYTEFLOW_PACKED __attribute__((__packed__))
#else
#error "ByteFlow requires a packed-struct attribute for this compiler"
#endif
#endif

typedef void (*ByteFlowSendFn_t)(uint8_t *buffer, size_t buffer_len);

/**
 * @brief User context for ByteFlow sender.
 */
typedef struct {
    ByteFlowSendFn_t send;
    uint8_t *buffer;
    size_t buffer_len;
    uint16_t group_addr; ///< Used by HeaderRouted profiles; ignored by TagRouted profiles
    uint8_t protocol_id; ///< 0 selects BYTEFLOW_PROTOCOL_ID (BF1-Std-HeaderRouted)
} ByteFlowContext_t;

/**
 * @brief Sender state for building packets.
 * Fields are initialized by ByteFlowInit; do not modify directly.
 */
typedef struct {
    ByteFlowSendFn_t send;
    uint8_t *buffer;
    size_t buffer_len;
    uint16_t group_addr;
    uint8_t protocol_id;
    size_t buffer_remaining_len;
    uint8_t *msg_header;
    bool is_initialized;
    uint8_t packing_state;
} ByteFlowWriter_t;

/**
 * @brief Parsed message view.
 */
typedef struct {
    uint8_t protocol_id; ///< Exact BF1 wire-format identifier used by the parsed packet
    uint16_t group_addr; ///< HeaderRouted group address; 0 for TagRouted profiles
    uint16_t command;
    uint16_t count;
    uint16_t field_len;
    uint8_t const *data; ///< Raw field bytes; tag extraction remains command-specific
} ByteFlowMessage_t;

/**
 * @brief Field descriptor for adding tagged or untagged fields.
 */
typedef struct {
    uint16_t tag;     ///< Tag value (uses low byte if tag_len=1)
    uint8_t tag_len;   ///< 0, 1, or 2
    uint16_t data_len; ///< Length of data payload
    void const *data; ///< Pointer to data payload
} ByteFlowField_t;

typedef enum {
    BYTEFLOW_OK = 0,
    BYTEFLOW_FULL,
    BYTEFLOW_TOO_LARGE,
    BYTEFLOW_INVALID
} ByteFlowResult_t;

/**
 * @brief Iterator for parsing messages in a ByteFlow packet.
 */
typedef struct {
    uint8_t const *data;
    size_t data_len;
    size_t remaining_len;
    uint8_t const *msg_ptr;
    uint8_t protocol_id; ///< Exact BF1 wire-format identifier used by the parsed packet
    bool valid;
} ByteFlowIterator_t;

/**
 * @brief Initializes the sender state.
 */
bool ByteFlowInit(ByteFlowWriter_t *self, ByteFlowContext_t const *context);

/**
 * @brief Adds one field to the current message or starts a new one.
 * All fields in a message must have the same field_len (tag_len + data_len).
 * @return BYTEFLOW_OK on success, BYTEFLOW_FULL if packet has no room.
 */
ByteFlowResult_t ByteFlowAddField(ByteFlowWriter_t *self, uint16_t command,
                                ByteFlowField_t const *field);

/**
 * @brief Adds an untagged field.
 */
ByteFlowResult_t ByteFlowAdd(ByteFlowWriter_t *self, uint16_t command, void const *data,
                           uint16_t data_len);

/**
 * @brief Adds a field with 8-bit tag.
 */
ByteFlowResult_t ByteFlowAddTag8(ByteFlowWriter_t *self, uint16_t command, uint8_t tag,
                               void const *data, uint16_t data_len);

/**
 * @brief Adds a field with 16-bit tag.
 */
ByteFlowResult_t ByteFlowAddTag16(ByteFlowWriter_t *self, uint16_t command, uint16_t tag,
                                void const *data, uint16_t data_len);

/**
 * @brief Checks if the field can fit into the current packet state.
 * @return true if ByteFlowAdd would not return BYTEFLOW_FULL for this field.
 */
bool ByteFlowCanFit(ByteFlowWriter_t const *self, uint16_t field_len);

/**
 * @brief Tries to add a field; on BYTEFLOW_FULL sends packet and retries once.
 */
ByteFlowResult_t ByteFlowTryAdd(ByteFlowWriter_t *self, uint16_t command, void const *data,
                              uint16_t data_len);

ByteFlowResult_t ByteFlowTryAddTag8(ByteFlowWriter_t *self, uint16_t command, uint8_t tag,
                                  void const *data, uint16_t data_len);

ByteFlowResult_t ByteFlowTryAddTag16(ByteFlowWriter_t *self, uint16_t command, uint16_t tag,
                                   void const *data, uint16_t data_len);

/**
 * @brief Sends only the actual packet length and resets the sender state.
 */
void ByteFlowSendPacket(ByteFlowWriter_t *self);

/**
 * @brief Creates an iterator for parsing a packet.
 */
ByteFlowIterator_t ByteFlowParse(uint8_t const *data, size_t data_len);

/**
 * @brief Checks if there are more messages to parse.
 */
bool ByteFlowIterHasNext(ByteFlowIterator_t *iter);

/**
 * @brief Returns the next message and advances the iterator.
 */
ByteFlowMessage_t ByteFlowIterNext(ByteFlowIterator_t *iter);

#ifdef __cplusplus
}
#endif

#endif // BYTEFLOW_BYTEFLOW_H_
