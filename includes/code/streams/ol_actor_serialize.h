/**
 * @file ol_actor_serialize.h
 * @brief Message serialization for inter-process communication in actor system
 * 
 * @details Provides message serialization capabilities for safe transfer of
 * messages between isolated actor processes. Supports multiple formats and
 * features like compression and encryption for performance and security.
 * 
 * Key features:
 * - Multiple serialization formats (binary, MessagePack, JSON, custom)
 * - Optional compression and encryption
 * - Data integrity validation with checksums
 * - Process ID tracking for message routing
 * - Custom serialization callbacks for complex data types
 * 
 * @note Serialization adds overhead but is necessary for safe inter-process
 *       communication. Consider performance implications for high-throughput
 *       scenarios.
 * 
 * @author OverLab Group
 * @version 1.3.0
 * @date 2026
 */

#ifndef OL_SERIALIZE_H
#define OL_SERIALIZE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/**
 * @brief Process ID type for tracking message senders and receivers
 */
typedef uint64_t ol_pid_t;

/**
 * @brief Serialization format enumeration
 * 
 * @details Different serialization formats offer trade-offs between
 * speed, size, and human-readability.
 */
typedef enum {
    OL_SERIALIZE_BINARY,  /**< Raw binary format (fastest, smallest) */
    OL_SERIALIZE_MSGPACK, /**< MessagePack format (good balance) */
    OL_SERIALIZE_JSON,    /**< JSON format (human readable, largest) */
    OL_SERIALIZE_CUSTOM   /**< Custom format with user callbacks */
} ol_serialize_format_t;

/**
 * @brief Serialization flags for controlling behavior
 * 
 * @details Flags can be combined using bitwise OR to enable
 * multiple features simultaneously.
 */
typedef enum {
    OL_SERIALIZE_COMPRESS = 1 << 0, /**< Enable data compression */
    OL_SERIALIZE_ENCRYPT = 1 << 1,  /**< Enable data encryption */
    OL_SERIALIZE_VALIDATE = 1 << 2, /**< Add integrity checksum */
    OL_SERIALIZE_SHALLOW = 1 << 3   /**< Shallow copy (no deep serialization) */
} ol_serialize_flags_t;

/**
 * @brief Serialized message structure
 *
 * @details Contains serialized data and metadata required for
 * deserialization, validation, and routing.
 */
typedef struct {
    uint8_t* data;
    size_t size;
    ol_serialize_format_t format;
    uint32_t flags;
    uint64_t checksum;
    uint64_t timestamp;
    ol_pid_t sender_pid;
    ol_pid_t receiver_pid;
} ol_serialized_msg_t;


/**
 * @brief Serialized message structure
 * 
 * @details Contains both the serialized data and metadata needed for
 * deserialization, validation, and routing.
 */
/**
 * @brief OLSRT_CALLBACK_OWNERSHIP_CONTRACT
 *
 * Ownership and lifetime contract for custom serialization callbacks:
 *
 * - `serialize` returns a newly allocated serialized buffer. The runtime
 *   releases it after copying the bytes into the message, using
 *   `free_serialized` when provided; otherwise it uses `free()`. If
 *   `free_serialized` is NULL, the returned buffer MUST be compatible with
 *   `free()`.
 * - `deserialize` returns the custom output object and sets `out_size`.
 *   The caller owns that object. It must release it with
 *   `free_deserialized` when provided; otherwise it must use `free()`.
 *   If `free_deserialized` is NULL, the returned object MUST be compatible
 *   with `free()`.
 * - `custom_data` is borrowed by callbacks. The configuring caller owns it
 *   and must keep it alive while callbacks may execute and, for custom
 *   deserialized objects, until those objects are released by the matching
 *   `free_deserialized` callback.
 * - `custom_free` is not called automatically when callbacks are replaced
 *   or cleared. Its invocation and the context it frees remain the
 *   configuring caller's responsibility.
 * - Callback function pointers and their associated context must remain
 *   valid for operations that captured a callback snapshot. Replacing the
 *   configuration does not cancel in-flight operations or invalidate
 *   returned custom objects.
 *
 * These requirements are part of the public API contract.
 */

typedef struct {
    /**
     * @brief Serialize custom data.
     *
     * @param data Original data.
     * @param size Original data size.
     * @param out_size Receives serialized data size.
     * @param custom_data User-provided callback context.
     * @return Serialized buffer, or NULL on failure.
     *
     * @ownership The implementation owns the returned buffer.
     * It is released with free_serialized when provided, otherwise free().
     */
    void* (*serialize)(const void* data,
                       size_t size,
                       size_t* out_size,
                       void* custom_data);

    /**
     * @brief Deserialize custom data.
     *
     * @param serialized Serialized input buffer.
     * @param size Serialized input size.
     * @param out_size Receives actual deserialized output size.
     * @param custom_data User-provided callback context.
     * @return Deserialized object, or NULL on failure.
     *
     * @ownership On success, ownership transfers to the caller.
     * The caller releases it with free_deserialized when provided,
     * otherwise free().
     *
     * @note Keep the matching callback configuration and custom_data alive
     * until the returned object has been released.
     */
    void* (*deserialize)(const void* serialized,
                         size_t size,
                         size_t* out_size,
                         void* custom_data);

    /**
     * @brief Release a serialized buffer.
     * @param serialized Serialized buffer.
     * @param custom_data User-provided callback context.
     */
    void (*free_serialized)(void* serialized, void* custom_data);

    /**
     * @brief Release a deserialized object.
     * @param deserialized Deserialized object.
     * @param custom_data User-provided callback context.
     *
     * @note If NULL, the caller must use free().
     */
    void (*free_deserialized)(void* deserialized, void* custom_data);

    /**
     * @brief User-provided callback context.
     *
     * @note The caller owns its lifetime and must keep it valid while
     * callbacks or custom outputs depend on it.
     */
    void* custom_data;

    /**
     * @brief Optional callback to release custom_data.
     *
     * @note Not automatically invoked by ol_serialize_set_callbacks().
     * Context lifetime management remains the caller's responsibility.
     */
    void (*custom_free)(void* custom_data);
} ol_serialize_callbacks_t;

/**
 * @brief Serialize data for inter-process transfer
 * 
 * @param data Data to serialize (must not be NULL)
 * @param size Data size in bytes (must be > 0)
 * @param format Serialization format to use
 * @param flags Serialization flags (bitwise OR of ol_serialize_flags_t)
 * @param sender_pid Sender process ID (0 for unknown)
 * @param receiver_pid Receiver process ID (0 for broadcast)
 * @return ol_serialized_msg_t* Serialized message, NULL on failure
 * 
 * @details The serialization process includes:
 * 1. Custom serialization (if callbacks set)
 * 2. Compression (if OL_SERIALIZE_COMPRESS flag)
 * 3. Checksum calculation (if OL_SERIALIZE_VALIDATE flag)
 * 4. Header creation with metadata
 *
 * @note OL_SERIALIZE_ENCRYPT is currently unsupported. Requests using this
 * flag are rejected; no encryption is performed.
 * 
 * @note The returned message must be freed with ol_serialize_free().
 */
ol_serialized_msg_t* ol_serialize(const void* data,
                                  size_t size,
                                  ol_serialize_format_t format,
                                  uint32_t flags,
                                  ol_pid_t sender_pid,
                                  ol_pid_t receiver_pid);

/**
 * @brief Deserialize message back to original data
 * 
 * @param msg Serialized message to deserialize (must not be NULL)
 * @param out_data Will receive pointer to deserialized data
 * @param out_size Will receive size of deserialized data
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 * 
 * @details The deserialization process reverses the serialization:
 * 1. Header validation (magic, version)
 * 2. Decompression (if compressed)
 * 3. Checksum validation (if validation flag)
 * 4. Custom deserialization (if custom format)
 *
 * Encrypted messages are currently rejected; authenticated encryption and
 * caller-managed key support are not implemented.
 * 
 * @note For OL_SERIALIZE_CUSTOM, release returned data with the matching
 *       free_deserialized callback and custom_data. If free_deserialized
 *       is NULL, use free(). Keep the matching callback configuration and
 *       context alive until the returned object is released.
 *
 * @note For standard formats, release returned data with free().
 */
int ol_deserialize(const ol_serialized_msg_t* msg,
                   void** out_data,
                   size_t* out_size);

/**
 * @brief Free serialized message and associated resources
 * 
 * @param msg Message to free (can be NULL)
 * 
 * @note Safe to call with NULL (no-op). Frees both the message
 * structure and its internal data buffer.
 */
void ol_serialize_free(ol_serialized_msg_t* msg);

/**
 * @brief Create deep copy of serialized message
 * 
 * @param src Source message to clone (must not be NULL)
 * @return ol_serialized_msg_t* Deep copy, NULL on failure
 * 
 * @note The returned copy is independent of the source. Both must
 * be freed separately with ol_serialize_free().
 */
ol_serialized_msg_t* ol_serialize_clone(const ol_serialized_msg_t* src);

/**
 * @brief Get message format
 * 
 * @param msg Serialized message
 * @return ol_serialize_format_t Format used, OL_SERIALIZE_BINARY if msg is NULL
 */
ol_serialize_format_t ol_serialize_get_format(const ol_serialized_msg_t* msg);

/**
 * @brief Get total message size
 * 
 * @param msg Serialized message
 * @return size_t Total size in bytes (including header), 0 if msg is NULL
 */
size_t ol_serialize_get_size(const ol_serialized_msg_t* msg);

/**
 * @brief Validate message integrity
 * 
 * @param msg Message to validate
 * @return bool true if message is valid, false otherwise
 * 
 * @details Performs basic validation including:
 * - NULL and size checks
 * - Magic number verification
 * - Version compatibility
 * - Checksum validation (if validation flag set)
 */
bool ol_serialize_validate(const ol_serialized_msg_t* msg);

/**
 * @brief Set custom serialization callbacks
 * 
 * @param callbacks Callback functions structure (NULL to clear)
 * 
 * @note Callbacks are used for OL_SERIALIZE_CUSTOM format.
 *       Setting callbacks is thread-safe. Callback functions are invoked
 *       without holding the internal mutex.
 *
 * @note The caller must keep callbacks, custom_data, and referenced
 *       resources alive while operations using callback snapshots run.
 *       Replacing or clearing callbacks does not invoke custom_free.
 *       Context lifetime management is the caller's responsibility.
 */
void ol_serialize_set_callbacks(const ol_serialize_callbacks_t* callbacks);

/**
 * @brief Compress data using internal algorithm
 * 
 * @param data Data to compress
 * @param size Data size in bytes
 * @param out_size Will receive compressed size
 * @return void* Compressed data buffer, NULL on failure
 * 
 * @note This is a convenience function exposing the internal
 *       compression algorithm. Caller must free the returned buffer.
 */
void* ol_serialize_compress(const void* data, size_t size, size_t* out_size);

/**
 * @brief Decompress data compressed with internal algorithm
 * 
 * @param compressed Compressed data
 * @param size Compressed size in bytes
 * @param out_size Will receive decompressed size
 * @return void* Decompressed data buffer, NULL on failure
 * 
 * @note This function decompresses data compressed by
 *       ol_serialize_compress(). Caller must free the returned buffer.
 */
void* ol_serialize_decompress(const void* compressed,
                              size_t size,
                              size_t* out_size);

#endif /* OL_SERIALIZE_H */
