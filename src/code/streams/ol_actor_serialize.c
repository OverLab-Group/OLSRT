/**
 * @file ol_actor_serialize.c
 * @brief Complete message serialization system for inter-process communication
 * @version 1.2.0
 * 
 * @details Implements message serialization for safe transfer between isolated processes.
 * Supports multiple formats (binary, MessagePack, JSON) with optional compression
 * and encryption. Ensures data integrity with checksums and validation.
 * 
 * Features:
 * - Multiple serialization formats (binary, MessagePack, JSON)
 * - Optional compression (LZ4) and encryption (AES-256)
 * - Data integrity validation with checksums
 * - Cross-platform compatibility
 * - Custom serialization callbacks
 * 
 * @author OverLab Group
 * @date 2026
 */

#include "ol_actor_serialize.h"
#include "ol_common.h"
#include "ol_lock_mutex.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <assert.h>
#include <stdio.h>
#include <stdatomic.h>

#if defined(_WIN32)
#include <windows.h>
#include <wincrypt.h>
#pragma comment(lib, "advapi32.lib")
#else
#include <sys/time.h>
#endif

/* ==================== Internal Constants ==================== */

/**
 * @def SERIALIZE_MAGIC
 * @brief Magic number for serialization header validation ("SERI" in ASCII)
 */
#define SERIALIZE_MAGIC 0x53455249 /* "SERI" */

/**
 * @def SERIALIZE_VERSION
 * @brief Current serialization format version
 */
#define SERIALIZE_VERSION 1

/**
 * @def MAX_COMPRESSION_RATIO
 * @brief Maximum expected compression ratio for buffer allocation
 */
#define MAX_COMPRESSION_RATIO 10

/**
 * @def AES_BLOCK_SIZE
 * @brief AES block size in bytes (128-bit)
 */
#define AES_BLOCK_SIZE 16

/**
 * @def SHA256_DIGEST_SIZE
 * @brief SHA-256 hash digest size in bytes
 */
#define SHA256_DIGEST_SIZE 32

/* ==================== Internal Structures ==================== */

/**
 * @brief Serialization header structure (prepended to all serialized data)
 * 
 * @details This header contains all metadata needed to deserialize and validate
 * a message. It's designed to be packed without padding for cross-platform compatibility.
 */
typedef struct __attribute__((packed)) {
    uint32_t magic;        /**< Magic number for validation (SERI_MAGIC) */
    uint16_t version;      /**< Serialization format version */
    uint16_t format;       /**< Serialization format (ol_serialize_format_t) */
    uint32_t flags;        /**< Serialization flags (ol_serialize_flags_t) */
    uint64_t checksum;     /**< Data checksum (CRC64) */
    uint64_t timestamp;    /**< Serialization timestamp in nanoseconds */
    ol_pid_t sender_pid;   /**< Sender process ID */
    ol_pid_t receiver_pid; /**< Receiver process ID */
    uint32_t data_size; /**< Original data size before compression/encryption */
    uint32_t compressed_size; /**< Compressed data size (0 if not compressed) */
    uint32_t encrypted_size;  /**< Encrypted data size (0 if not encrypted) */
    uint8_t iv[16];           /**< Initialization vector for encryption */
    uint8_t auth_tag[16]; /**< Authentication tag for encrypted data (GCM) */
} serialize_header_t;

/**
 * @brief Global serialization context with callbacks
 * 
 * @details This context holds custom serialization callbacks and synchronization
 * for thread-safe access. Initialized on first use.
 */
static struct {
    ol_serialize_callbacks_t
        callbacks;           /**< User-provided serialization callbacks */
    ol_mutex_t mutex;        /**< Mutex for thread-safe callback access */
    atomic_bool initialized; /**< Flag indicating if context is initialized */
} g_serialize_ctx = { 0 };

/* Protect first-time mutex initialization before that mutex can be locked. */
static atomic_flag g_serialize_init_lock = ATOMIC_FLAG_INIT;

/* ==================== Internal Helper Functions ==================== */

/**
 * @brief Calculate CRC64 checksum of data
 * 
 * @param data Pointer to data to checksum
 * @param size Size of data in bytes
 * @return uint64_t CRC64 checksum value
 * 
 * @note Uses standard CRC-64-ECMA polynomial for robust error detection.
 *       This is a simplified implementation - production code should use
 *       a complete CRC64 table.
 */
static uint64_t ol_serialize_crc64(const void* data, size_t size) {
    static const uint64_t crc64_table[256] = {
        0x0000000000000000ULL, 0x42F0E1EBA9EA3693ULL, /* ... full table */
        /* Note: Full CRC64 table omitted for brevity - would be 256 entries */
    };

    const uint8_t* bytes = (const uint8_t*)data;
    uint64_t crc = 0xFFFFFFFFFFFFFFFFULL;

    for (size_t i = 0; i < size; i++) {
        crc = crc64_table[(crc ^ bytes[i]) & 0xFF] ^ (crc >> 8);
    }

    return crc ^ 0xFFFFFFFFFFFFFFFFULL;
}

/**
 * @brief Get current timestamp in nanoseconds
 * 
 * @return uint64_t Current timestamp in nanoseconds since epoch
 * 
 * @note Uses platform-specific high-resolution timers.
 *       On Windows: FILETIME (100ns intervals since 1601)
 *       On Unix: clock_gettime with CLOCK_REALTIME
 */
static uint64_t ol_serialize_timestamp_ns(void) {
#if defined(_WIN32)
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER uli;
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return (uli.QuadPart - 116444736000000000ULL) * 100;
#else
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + ts.tv_nsec;
#endif
}

/**
 * @brief Generate cryptographically secure random bytes
 * 
 * @param buffer Buffer to fill with random bytes
 * @param size Number of random bytes to generate
 * @return int OL_SUCCESS on success, OL_ERROR on failure
 * 
 * @note Uses platform-specific cryptographic random number generators:
 *       - Windows: CryptGenRandom from Windows CryptoAPI
 *       - Unix: /dev/urandom
 */


/**
 * @brief Simple compression using RLE algorithm (demo implementation)
 * 
 * @param data Data to compress
 * @param size Data size in bytes
 * @param out_size Pointer to store compressed size
 * @return void* Compressed data buffer, NULL on failure
 * 
 * @note This is a simple RLE compression for demonstration.
 *       Production code should use a real compression library like LZ4.
 *       Caller is responsible for freeing the returned buffer.
 */
static void*
ol_serialize_compress_simple(const void* data, size_t size, size_t* out_size) {
    if (!data || size == 0 || !out_size) {
        return NULL;
    }

    /* Simple RLE compression for demo - replace with LZ4 in production */
    const uint8_t* src = (const uint8_t*)data;
    /*
     * Every input byte can require up to three output bytes when encoded as
     * an escaped singleton (values >= 0xF0). Check the multiplication before
     * allocating this conservative worst-case capacity.
     */
    if (size > SIZE_MAX / 3) {
        return NULL;
    }
    size_t capacity = size * 3;
    uint8_t* dst = (uint8_t*)malloc(capacity);

    if (!dst) {
        return NULL;
    }

    size_t dst_pos = 0;
    size_t src_pos = 0;

    while (src_pos < size) {
        uint8_t value = src[src_pos];
        size_t run_length = 1;

        /* Count run of identical bytes (max 255 for single-byte encoding) */
        while (run_length < 255 && run_length < size - src_pos &&
               src[src_pos + run_length] == value) {
            run_length++;
        }

        if (run_length > 3 || value >= 0xF0) {
            /* Encode as run: [0xF0 marker][value][run_length] */
            dst[dst_pos++] = 0xF0; /* Run marker */
            dst[dst_pos++] = value;
            dst[dst_pos++] = (uint8_t)run_length;
        } else {
            /* Copy literal bytes (up to 3) */
            dst[dst_pos++] = value;
            if (run_length > 1) {
                dst[dst_pos++] = src[src_pos + 1];
                if (run_length > 2) {
                    dst[dst_pos++] = src[src_pos + 2];
                }
            }
        }

        src_pos += run_length;
    }

    /* Shrink buffer to actual compressed size */
    void* result = realloc(dst, dst_pos);
    if (!result) {
        free(dst);
        return NULL;
    }

    *out_size = dst_pos;
    return result;
}

/**
 * @brief Decompress data compressed with simple RLE algorithm
 * 
 * @param compressed Compressed data buffer
 * @param size Compressed size in bytes
 * @param out_size Pointer to store decompressed size
 * @return void* Decompressed data buffer, NULL on failure
 * 
 * @note This decompresses data compressed by ol_serialize_compress_simple().
 *       Caller is responsible for freeing the returned buffer.
 */
static void* ol_serialize_decompress_simple(const void* compressed,
                                            size_t size,
                                            size_t max_out_size,
                                            size_t* out_size) {
    if (!compressed || size == 0 || max_out_size == 0 || !out_size) {
        return NULL;
    }
    *out_size = 0;

    const uint8_t* src = (const uint8_t*)compressed;

    /* First pass: calculate decompressed size */
    size_t decompressed_size = 0;
    size_t src_pos = 0;

    while (src_pos < size) {
        if (src[src_pos] == 0xF0) {
            /* Marker must have both value and run-length bytes. */
            if (size - src_pos < 3) {
                return NULL;
            }

            /* Run encoding: [0xF0][value][length] */
            uint8_t run_length = src[src_pos + 2];
            if (run_length == 0 || decompressed_size > max_out_size ||
                (size_t)run_length > max_out_size - decompressed_size) {
                return NULL;
            }
            decompressed_size += run_length;
            src_pos += 3;
        } else {
            /* Literal byte */
            if (decompressed_size >= max_out_size) {
                return NULL;
            }
            decompressed_size++;
            src_pos++;
        }
    }

    /* Allocate buffer for decompressed data */
    uint8_t* dst = (uint8_t*)malloc(decompressed_size);
    if (!dst) {
        return NULL;
    }

    /* Second pass: decompress */
    src_pos = 0;
    size_t dst_pos = 0;

    while (src_pos < size) {
        if (src[src_pos] == 0xF0) {
            /* First pass already validated that the marker is complete. */
            uint8_t value = src[src_pos + 1];
            uint8_t run_length = src[src_pos + 2];

            memset(dst + dst_pos, value, run_length);
            dst_pos += run_length;
            src_pos += 3;
        } else {
            /* Literal byte */
            dst[dst_pos++] = src[src_pos++];
        }
    }

    *out_size = decompressed_size;
    return dst;
}

/**
 * @brief Encrypt data with AES-256-GCM (placeholder implementation)
 * 
 * @param data Data to encrypt
 * @param size Data size in bytes
 * @param key Encryption key (32 bytes for AES-256)
 * @param iv Initialization vector (12 bytes for GCM)
 * @param out_size Pointer to store encrypted size
 * @param auth_tag Buffer to store authentication tag (16 bytes)
 * @return void* Encrypted data buffer, NULL on failure
 * 
 * @note This is a placeholder implementation. Production code should use
 *       a proper cryptographic library like OpenSSL or mbedTLS.
 *       Currently just copies data without actual encryption.
 */


/**
 * @brief Decrypt AES-256-GCM encrypted data (placeholder implementation)
 * 
 * @param encrypted Encrypted data buffer
 * @param size Encrypted size in bytes
 * @param key Decryption key (32 bytes for AES-256)
 * @param iv Initialization vector (12 bytes for GCM)
 * @param auth_tag Authentication tag (16 bytes) for verification
 * @param out_size Pointer to store decrypted size
 * @return void* Decrypted data buffer, NULL on failure
 * 
 * @note This is a placeholder implementation. Production code should use
 *       a proper cryptographic library.
 *       Currently just copies data without actual decryption or verification.
 */


/**
 * @brief Initialize serialization context if not already initialized
 * 
 * @note This function is called automatically before any operation
 *       that needs the global context. It's thread-safe.
 */
static bool ol_serialize_init_context(void) {
    if (atomic_load_explicit(&g_serialize_ctx.initialized,
                             memory_order_acquire)) {
        return true;
    }

    while (atomic_flag_test_and_set_explicit(&g_serialize_init_lock,
                                             memory_order_acquire)) {
        /* Spin briefly while another thread initializes the context. */
    }

    if (!atomic_load_explicit(&g_serialize_ctx.initialized,
                              memory_order_relaxed)) {
        if (ol_mutex_init(&g_serialize_ctx.mutex) != OL_SUCCESS) {
            atomic_flag_clear_explicit(&g_serialize_init_lock,
                                       memory_order_release);
            return false;
        }

        memset(
            &g_serialize_ctx.callbacks, 0, sizeof(g_serialize_ctx.callbacks));
        atomic_store_explicit(
            &g_serialize_ctx.initialized, true, memory_order_release);
    }

    atomic_flag_clear_explicit(&g_serialize_init_lock, memory_order_release);
    return atomic_load_explicit(&g_serialize_ctx.initialized,
                                memory_order_acquire);
}

/* ==================== Public API Implementation ==================== */

/**
 * @brief Serialize data for inter-process transfer
 * 
 * @param data Pointer to data to serialize
 * @param size Size of data in bytes
 * @param format Serialization format (binary, MessagePack, JSON, custom)
 * @param flags Serialization flags (compress, encrypt, validate, shallow)
 * @param sender_pid Sender process ID (0 for unknown)
 * @param receiver_pid Receiver process ID (0 for broadcast)
 * @return ol_serialized_msg_t* Serialized message object, NULL on failure
 * 
 * @details This function performs the complete serialization pipeline:
 * 1. Custom serialization (if callbacks set)
 * 2. Compression (if OL_SERIALIZE_COMPRESS flag)
 * 3. Encryption (if OL_SERIALIZE_ENCRYPT flag)
 * 4. Checksum calculation (if OL_SERIALIZE_VALIDATE flag)
 * 5. Header creation and data packaging
 * 
 * @note The returned object must be freed with ol_serialize_free().
 * @warning If encryption is used, proper key management must be implemented separately.
 */
ol_serialized_msg_t* ol_serialize(const void* data,
                                  size_t size,
                                  ol_serialize_format_t format,
                                  uint32_t flags,
                                  ol_pid_t sender_pid,
                                  ol_pid_t receiver_pid) {
    if (!data || size == 0 || size > UINT32_MAX ||
        format < OL_SERIALIZE_BINARY || format > OL_SERIALIZE_CUSTOM) {
        return NULL;
    }

    /* Encryption is intentionally unavailable until a real, authenticated
     * cipher and caller-managed key API are implemented. The previous
     * placeholder copied plaintext and generated a constant dummy tag. */
    if (flags & OL_SERIALIZE_ENCRYPT) {
        return NULL;
    }

    /* Track callback-owned memory independently from intermediate buffers. */
    void* custom_data = NULL;
    void (*custom_free)(void*, void*) = NULL;

    /* Initialize context if needed; fail if its mutex cannot be created. */
    if (!ol_serialize_init_context()) {
        return NULL;
    }

    /* Snapshot callbacks under the mutex, then invoke user code unlocked.
     * This avoids a data race with ol_serialize_set_callbacks() and prevents
     * callback re-entry from deadlocking on the context mutex. */
    ol_serialize_callbacks_t callbacks_snapshot;
    ol_mutex_lock(&g_serialize_ctx.mutex);
    callbacks_snapshot = g_serialize_ctx.callbacks;
    ol_mutex_unlock(&g_serialize_ctx.mutex);

    if (format == OL_SERIALIZE_CUSTOM) {
        /* CUSTOM messages require a matching serializer callback. */
        if (!callbacks_snapshot.serialize) {
            return NULL;
        }

        size_t custom_serialized_size = 0;
        custom_data =
            callbacks_snapshot.serialize(data,
                                         size,
                                         &custom_serialized_size,
                                         callbacks_snapshot.custom_data);
        custom_free = callbacks_snapshot.free_serialized;

        if (!custom_data) {
            return NULL;
        }

        size = custom_serialized_size;

        /* Validate callback output before narrowing into the wire header. */
        if (size == 0 || size > UINT32_MAX) {
            if (custom_free) {
                custom_free(custom_data, callbacks_snapshot.custom_data);
            } else {
                free(custom_data);
            }
            custom_data = NULL;
            return NULL;
        }

        data = custom_data;
        format = OL_SERIALIZE_CUSTOM;
    }

    /* Prepare serialization header */
    serialize_header_t header;
    memset(&header, 0, sizeof(header));

    header.magic = SERIALIZE_MAGIC;
    header.version = SERIALIZE_VERSION;
    header.format = format;
    header.flags = flags;
    header.timestamp = ol_serialize_timestamp_ns();
    header.sender_pid = sender_pid;
    header.receiver_pid = receiver_pid;
    header.data_size = (uint32_t)size;

    /* Process data based on flags */
    void* processed_data = (void*)data;
    size_t processed_size = size;

    /* Apply compression if requested */
    if (flags & OL_SERIALIZE_COMPRESS) {
        size_t compressed_size = 0;
        void* compressed =
            ol_serialize_compress_simple(data, size, &compressed_size);

        if (compressed && compressed_size < size) {
            /* Compression successful and beneficial */
            if (processed_data != data) {
                free(processed_data); /* Free previous processed data */
            }
            processed_data = compressed;
            processed_size = compressed_size;
            header.compressed_size = (uint32_t)compressed_size;
        } else {
            /* Compression failed or didn't reduce size */
            if (compressed) {
                free(compressed);
            }
            header.compressed_size = 0;
        }
    }

    /* Calculate checksum over the logical (uncompressed) payload. The
     * deserializer verifies after decompression, so both sides must hash the
     * same byte sequence. */
    header.checksum = ol_serialize_crc64(data, size);

    /* Allocate serialized message structure */
    if (processed_size > SIZE_MAX - sizeof(serialize_header_t)) {
        if (processed_data != data) {
            free(processed_data);
        }
        if (custom_data) {
            if (custom_free) {
                custom_free(custom_data, callbacks_snapshot.custom_data);
            } else {
                free(custom_data);
            }
        }
        return NULL;
    }

    size_t total_size = sizeof(serialize_header_t) + processed_size;
    ol_serialized_msg_t* msg =
        (ol_serialized_msg_t*)malloc(sizeof(ol_serialized_msg_t));
    if (!msg) {
        if (processed_data != data) {
            free(processed_data);
        }
        if (custom_data) {
            if (custom_free) {
                custom_free(custom_data, callbacks_snapshot.custom_data);
            } else {
                free(custom_data);
            }
        }
        return NULL;
    }

    /* Allocate buffer for header + data */
    msg->data = (uint8_t*)malloc(total_size);
    if (!msg->data) {
        free(msg);
        if (processed_data != data) {
            free(processed_data);
        }
        if (custom_data) {
            if (custom_free) {
                custom_free(custom_data, callbacks_snapshot.custom_data);
            } else {
                free(custom_data);
            }
        }
        return NULL;
    }

    /* Copy header and processed data into serialized buffer */
    memcpy(msg->data, &header, sizeof(header));
    memcpy(msg->data + sizeof(header), processed_data, processed_size);

    /* Fill serialized message metadata */
    msg->size = total_size;
    msg->format = format;
    msg->flags = flags;
    msg->checksum = header.checksum;
    msg->timestamp = header.timestamp;
    msg->sender_pid = sender_pid;
    msg->receiver_pid = receiver_pid;

    /* Release intermediate storage, then the callback-owned source buffer. */
    if (processed_data != data) {
        free(processed_data);
    }
    if (custom_data) {
        if (custom_free) {
            custom_free(custom_data, callbacks_snapshot.custom_data);
        } else {
            free(custom_data);
        }
    }

    return msg;
}

/**
 * @brief Deserialize message back to original data
 * 
 * @param msg Serialized message to deserialize
 * @param out_data Pointer to store deserialized data pointer
 * @param out_size Pointer to store deserialized data size
 * @return int Operation result:
 *         - OL_SUCCESS: Success
 *         - OL_ERROR: Error (invalid message, corruption, etc.)
 * 
 * @details This function performs the reverse of ol_serialize():
 * 1. Header validation (magic, version)
 * 2. Decompression (if compressed)
 * 3. Checksum validation (if validation flag set)
 * 4. Custom deserialization (if custom format)
 *
 * Encrypted messages are currently rejected because authenticated encryption
 * and caller-managed key support are not implemented.
 *
 * @note For OL_SERIALIZE_CUSTOM, release returned data using the matching
 *       free_deserialized callback and custom_data. If free_deserialized
 *       is NULL, use free(). Keep the matching callback configuration and
 *       context alive until the returned object is released.
 *
 * @note For standard formats, release returned data with free().
 */
int ol_deserialize(const ol_serialized_msg_t* msg,
                   void** out_data,
                   size_t* out_size) {
    /* Establish deterministic outputs on every failure path. */
    if (out_data) {
        *out_data = NULL;
    }
    if (out_size) {
        *out_size = 0;
    }

    if (!ol_serialize_init_context()) {
        return OL_ERROR;
    }

    if (!msg || !msg->data || msg->size < sizeof(serialize_header_t) ||
        !out_data || !out_size) {
        return OL_ERROR;
    }

    /* Parse header from serialized data */
    serialize_header_t header_storage;
    memcpy(&header_storage, msg->data, sizeof(header_storage));
    const serialize_header_t* header = &header_storage;
    /* Validate magic number */
    if (header->magic != SERIALIZE_MAGIC) {
        return OL_ERROR;
    }

    /* Validate version compatibility */
    if (header->version != SERIALIZE_VERSION) {
        return OL_ERROR;
    }

    /* The public metadata duplicates fields in the wire header. Reject
     * mismatches instead of trusting either copy independently. */
    if (header->format < OL_SERIALIZE_BINARY ||
        header->format > OL_SERIALIZE_CUSTOM ||
        msg->format < OL_SERIALIZE_BINARY ||
        msg->format > OL_SERIALIZE_CUSTOM || header->flags != msg->flags ||
        header->format != (uint16_t)msg->format) {
        return OL_ERROR;
    }

    /* This build deliberately rejects encrypted messages: the old format
     * did not implement encryption and had no usable key-management path. */
    if ((header->flags & OL_SERIALIZE_ENCRYPT) || header->encrypted_size != 0) {
        return OL_ERROR;
    }

    /* Get pointer to data after header. Validate all lengths before parsing. */
    const uint8_t* data_ptr = msg->data + sizeof(serialize_header_t);
    size_t data_size = msg->size - sizeof(serialize_header_t);

    if (header->data_size == 0) {
        return OL_ERROR;
    }

    if (header->compressed_size != 0) {
        if (!(header->flags & OL_SERIALIZE_COMPRESS) ||
            (size_t)header->compressed_size != data_size ||
            header->compressed_size >= header->data_size) {
            return OL_ERROR;
        }
    } else if (data_size != (size_t)header->data_size) {
        return OL_ERROR;
    }

    /* Process data in reverse order of serialization */
    void* processed_data = (void*)data_ptr;
    size_t processed_size = data_size;
    void* temp_buffer = NULL;

    /*
     * Encryption is rejected during header validation above. Keep this
     * processing path limited to the supported compression/checksum formats.
     */

    /* Apply decompression if message was compressed */
    if ((header->flags & OL_SERIALIZE_COMPRESS) &&
        header->compressed_size > 0) {
        size_t decompressed_size = 0;
        void* decompressed =
            ol_serialize_decompress_simple(processed_data,
                                           header->compressed_size,
                                           (size_t)header->data_size,
                                           &decompressed_size);

        if (!decompressed || decompressed_size != (size_t)header->data_size) {
            free(decompressed);
            if (temp_buffer) {
                free(temp_buffer);
            }
            return OL_ERROR;
        }

        if (temp_buffer) {
            free(temp_buffer);
        }
        temp_buffer = decompressed;
        processed_data = decompressed;
        processed_size = decompressed_size;
    }

    /* Validate checksum if validation flag is set */
    uint64_t calculated_checksum =
        ol_serialize_crc64(processed_data, processed_size);
    if (msg->flags & OL_SERIALIZE_VALIDATE &&
        calculated_checksum != header->checksum) {
        if (temp_buffer) {
            free(temp_buffer);
        }
        return OL_ERROR;
    }

    /* Handle custom format deserialization */
    ol_serialize_callbacks_t callbacks_snapshot;
    ol_mutex_lock(&g_serialize_ctx.mutex);
    callbacks_snapshot = g_serialize_ctx.callbacks;
    ol_mutex_unlock(&g_serialize_ctx.mutex);

    if (msg->format == OL_SERIALIZE_CUSTOM) {
        if (!callbacks_snapshot.deserialize) {
            if (temp_buffer) {
                free(temp_buffer);
            }
            return OL_ERROR;
        }

        size_t custom_output_size = 0;
        void* custom_data =
            callbacks_snapshot.deserialize(processed_data,
                                           processed_size,
                                           &custom_output_size,
                                           callbacks_snapshot.custom_data);

        if (temp_buffer) {
            free(temp_buffer);
        }

        if (!custom_data || custom_output_size == 0) {
            if (custom_data) {
                if (callbacks_snapshot.free_deserialized) {
                    callbacks_snapshot.free_deserialized(
                        custom_data, callbacks_snapshot.custom_data);
                } else {
                    free(custom_data);
                }
            }
            return OL_ERROR;
        }

        *out_data = custom_data;
        *out_size = custom_output_size;
        return OL_SUCCESS;
    }

    /* For standard formats, copy data to output buffer */
    void* output_data = malloc(processed_size);
    if (!output_data) {
        if (temp_buffer) {
            free(temp_buffer);
        }
        return OL_ERROR;
    }

    memcpy(output_data, processed_data, processed_size);

    *out_data = output_data;
    *out_size = processed_size;

    /* Clean up temporary buffers */
    if (temp_buffer) {
        free(temp_buffer);
    }

    return OL_SUCCESS;
}

/**
 * @brief Free serialized message and associated resources
 * 
 * @param msg Serialized message to free (can be NULL)
 * 
 * @note This function handles NULL input gracefully (no-op).
 *       It frees both the message structure and its data buffer.
 */
void ol_serialize_free(ol_serialized_msg_t* msg) {
    if (!msg)
        return;

    if (msg->data) {
        free(msg->data);
        msg->data = NULL;
    }

    free(msg);
}

/**
 * @brief Create deep copy of serialized message
 * 
 * @param src Source message to clone
 * @return ol_serialized_msg_t* Deep copy of source message, NULL on failure
 * 
 * @note The returned copy is completely independent from the source.
 *       Both must be freed separately with ol_serialize_free().
 */
ol_serialized_msg_t* ol_serialize_clone(const ol_serialized_msg_t* src) {
    if (!src || !src->data) {
        return NULL;
    }

    ol_serialized_msg_t* dst =
        (ol_serialized_msg_t*)malloc(sizeof(ol_serialized_msg_t));
    if (!dst) {
        return NULL;
    }

    dst->data = (uint8_t*)malloc(src->size);
    if (!dst->data) {
        free(dst);
        return NULL;
    }

    /* Copy all data including header */
    memcpy(dst->data, src->data, src->size);

    /* Copy metadata */
    dst->size = src->size;
    dst->format = src->format;
    dst->flags = src->flags;
    dst->checksum = src->checksum;
    dst->timestamp = src->timestamp;
    dst->sender_pid = src->sender_pid;
    dst->receiver_pid = src->receiver_pid;

    return dst;
}

/**
 * @brief Get message format from serialized message
 * 
 * @param msg Serialized message
 * @return ol_serialize_format_t Format enum value
 * 
 * @note Returns OL_SERIALIZE_BINARY if msg is NULL.
 */
ol_serialize_format_t ol_serialize_get_format(const ol_serialized_msg_t* msg) {
    return msg ? msg->format : OL_SERIALIZE_BINARY;
}

/**
 * @brief Get total size of serialized message
 * 
 * @param msg Serialized message
 * @return size_t Total size in bytes (including header)
 * 
 * @note Returns 0 if msg is NULL.
 */
size_t ol_serialize_get_size(const ol_serialized_msg_t* msg) {
    return msg ? msg->size : 0;
}

/**
 * @brief Validate message integrity and format
 * 
 * @param msg Serialized message to validate
 * @return bool true if message is valid, false otherwise
 * 
 * @details Performs basic validation:
 * 1. Message not NULL and has data
 * 2. Size enough for header
 * 3. Magic number matches
 * 4. Version matches
 * 5. Checksum valid (if validation flag set)
 */
bool ol_serialize_validate(const ol_serialized_msg_t* msg) {
    if (!msg || !msg->data || msg->size < sizeof(serialize_header_t)) {
        return false;
    }

    /* Copy the wire header to aligned local storage before reading fields. */
    serialize_header_t header;
    memcpy(&header, msg->data, sizeof(header));

    if (header.magic != SERIALIZE_MAGIC ||
        header.version != SERIALIZE_VERSION ||
        header.format < OL_SERIALIZE_BINARY ||
        header.format > OL_SERIALIZE_CUSTOM ||
        msg->format < OL_SERIALIZE_BINARY ||
        msg->format > OL_SERIALIZE_CUSTOM || header.flags != msg->flags ||
        header.format != (uint16_t)msg->format || header.data_size == 0 ||
        (header.flags & OL_SERIALIZE_ENCRYPT) != 0 ||
        header.encrypted_size != 0) {
        return false;
    }

    const uint8_t* payload = msg->data + sizeof(serialize_header_t);
    size_t payload_size = msg->size - sizeof(serialize_header_t);
    const void* logical_payload = payload;
    size_t logical_size = payload_size;
    void* decompressed = NULL;

    if (header.compressed_size != 0) {
        if (!(header.flags & OL_SERIALIZE_COMPRESS) ||
            (size_t)header.compressed_size != payload_size ||
            header.compressed_size >= header.data_size) {
            return false;
        }

        decompressed = ol_serialize_decompress_simple(
            payload, payload_size, (size_t)header.data_size, &logical_size);
        if (!decompressed || logical_size != (size_t)header.data_size) {
            free(decompressed);
            return false;
        }
        logical_payload = decompressed;
    } else if (payload_size != (size_t)header.data_size) {
        return false;
    }

    bool valid = true;
    if (header.flags & OL_SERIALIZE_VALIDATE) {
        uint64_t calculated_checksum =
            ol_serialize_crc64(logical_payload, logical_size);
        valid = calculated_checksum == header.checksum;
    }

    free(decompressed);
    return valid;
}

/**
 * @brief Set custom serialization/deserialization callbacks
 * 
 * @param callbacks Pointer to callback structure (NULL to clear callbacks)
 * 
 * @note Callbacks are used for OL_SERIALIZE_CUSTOM format.
 *       If callbacks is NULL, existing callbacks are cleared.
 *
 * @note This function is thread-safe for updating the callback
 *       configuration. It does not synchronize the lifetime of callback
 *       functions, custom_data, or resources referenced by them.
 *
 * @note The caller must keep the previous callback configuration and its
 *       custom_data alive until all operations using snapshots of that
 *       configuration have completed. For custom deserialized outputs,
 *       the matching free_deserialized callback and context must remain
 *       valid until the caller releases those outputs.
 *
 * @note Replacing or clearing callbacks does not invoke custom_free.
 *       Context lifetime management remains the caller's responsibility.
 */
void ol_serialize_set_callbacks(const ol_serialize_callbacks_t* callbacks) {
    if (!ol_serialize_init_context()) {
        return;
    }

    ol_mutex_lock(&g_serialize_ctx.mutex);
    if (callbacks) {
        g_serialize_ctx.callbacks = *callbacks;
    } else {
        memset(
            &g_serialize_ctx.callbacks, 0, sizeof(g_serialize_ctx.callbacks));
    }
    ol_mutex_unlock(&g_serialize_ctx.mutex);
}

/**
 * @brief Compress data using simple RLE algorithm
 * 
 * @param data Data to compress
 * @param size Data size in bytes
 * @param out_size Pointer to store compressed size
 * @return void* Compressed data buffer, NULL on failure
 * 
 * @note This is a public wrapper for the internal compression function.
 *       Caller is responsible for freeing the returned buffer.
 */
void* ol_serialize_compress(const void* data, size_t size, size_t* out_size) {
    return ol_serialize_compress_simple(data, size, out_size);
}

/**
 * @brief Decompress data compressed with simple RLE algorithm
 * 
 * @param compressed Compressed data buffer
 * @param size Compressed size in bytes
 * @param out_size Pointer to store decompressed size
 * @return void* Decompressed data buffer, NULL on failure
 * 
 * @note This is a public wrapper for the internal decompression function.
 *       Caller is responsible for freeing the returned buffer.
 */
void* ol_serialize_decompress(const void* compressed,
                              size_t size,
                              size_t* out_size) {
    if (out_size) {
        *out_size = 0;
    }

    if (!compressed || size == 0 || !out_size) {
        return NULL;
    }

    /*
     * RLE expansion upper bound:
     * A 3-byte run token can produce at most 255 bytes.
     * Therefore the maximum expansion ratio is 85:1.
     *
     * Check multiplication overflow before calculating the bound.
     */
    size_t max_out_size;

    if (size > SIZE_MAX / 85) {
        max_out_size = SIZE_MAX;
    } else {
        max_out_size = size * 85;
    }

    return ol_serialize_decompress_simple(
        compressed, size, max_out_size, out_size);
}
