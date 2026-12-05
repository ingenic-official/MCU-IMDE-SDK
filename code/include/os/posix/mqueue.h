#ifndef _MQUEUE_H_
#define _MQUEUE_H_

#include <time.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int mqd_t;

struct mq_attr {
    long mq_flags;     /* Message queue flags.  */
    long mq_maxmsg;    /* Maximum number of messages.  */
    long mq_msgsize;   /* Maximum message size.  */
    long mq_curmsgs;   /* Number of messages currently queued.  */
};

/**
 * @brief Open an existing message queue or create a new one.
 * @param name Queue name. It must be non-NULL and begin with '/'.
 * @param oflag Open flags, such as O_CREAT, O_EXCL, O_RDWR, and O_NONBLOCK.
 *               When O_CREAT is set, the variadic arguments are a mode_t
 *               value followed by a pointer to struct mq_attr; a NULL
 *               attribute pointer selects the implementation defaults.
 * @return A message queue descriptor on success, or (mqd_t)-1 on failure.
 *         errno is set to EINVAL, EEXIST, ENOENT, ENOSPC, or ENOMEM as
 *         appropriate.
 * @note This function allocates resources and must be called from task context;
 *       it is not safe to call from an interrupt handler. When creating a
 *       queue, mq_maxmsg must be in [1, SEM_VALUE_MAX] and mq_msgsize must be
 *       in [1, INT_MAX].
 */
mqd_t mq_open(const char *name, int oflag, ...);

/**
 * @brief Send a message, waiting until space is available or a deadline expires.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param msg_ptr Message data. It may be NULL only when msg_len is zero.
 * @param msg_len Number of bytes to send; it must not exceed mq_msgsize.
 * @param msg_prio Message priority. Higher values are received first.
 * @param abstime Absolute timeout for the wait, or NULL to wait indefinitely.
 * @return 0 on success, or -1 on failure. errno is set to EBADF, EMSGSIZE,
 *         EINVAL, ENOMEM, ETIMEDOUT, or EAGAIN when O_NONBLOCK is enabled.
 * @note This function may block and is task-context only; it cannot be called
 *       from an interrupt handler.
 */
int mq_timedsend(mqd_t mqdes,
                 const char *msg_ptr,
                 size_t msg_len,
                 unsigned int msg_prio,
                 const struct timespec *abstime);

/**
 * @brief Receive the highest-priority message, waiting until one is available.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param msg_ptr Destination buffer; it must be non-NULL.
 * @param msg_len Destination buffer size; it must be at least mq_msgsize.
 * @param msg_prio Optional output for the received message priority; may be
 *                 NULL.
 * @param abstime Absolute timeout for the wait, or NULL to wait indefinitely.
 * @return The number of bytes copied on success, or -1 on failure. errno is
 *         set to EBADF, EMSGSIZE, EINVAL, ETIMEDOUT, or EAGAIN when
 *         O_NONBLOCK is enabled.
 * @note This function may block and is task-context only; it cannot be called
 *       from an interrupt handler.
 */
ssize_t mq_timedreceive(mqd_t mqdes,
                        char *msg_ptr,
                        size_t msg_len,
                        unsigned int *msg_prio,
                        const struct timespec *abstime);

/**
 * @brief Send a message, waiting indefinitely until space is available.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param msg_ptr Message data. It may be NULL only when msg_len is zero.
 * @param msg_len Number of bytes to send; it must not exceed mq_msgsize.
 * @param msg_prio Message priority. Higher values are received first.
 * @return 0 on success, or -1 on failure; see mq_timedsend() for errno values.
 * @note This function may block and is task-context only; it cannot be called
 *       from an interrupt handler.
 */
int mq_send(mqd_t mqdes,
            const char * msg_ptr,
            size_t msg_len,
            unsigned msg_prio );

/**
 * @brief Receive the highest-priority message, waiting indefinitely.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param msg_ptr Destination buffer; it must be non-NULL.
 * @param msg_len Destination buffer size; it must be at least mq_msgsize.
 * @param msg_prio Optional output for the received message priority; may be
 *                 NULL.
 * @return The number of bytes copied on success, or -1 on failure; see
 *         mq_timedreceive() for errno values.
 * @note This function may block and is task-context only; it cannot be called
 *       from an interrupt handler.
 */
ssize_t mq_receive(mqd_t mqdes,
                   char * msg_ptr,
                   size_t msg_len,
                   unsigned int * msg_prio);

/**
 * @brief Close a message queue descriptor.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @return 0 on success, or -1 on failure. errno is set to EBADF for an
 *         invalid descriptor or EBUSY while an operation is using it.
 * @note Closing a descriptor does not remove the named queue; call
 *       mq_unlink() when the queue should be removed after all descriptors
 *       are closed. This function is task-context only.
 */
int mq_close(mqd_t mqdes);

/**
 * @brief Mark a named message queue for removal.
 * @param name Queue name. It must be non-NULL and begin with '/'.
 * @return 0 on success, or -1 on failure. errno is set to EINVAL for an
 *         invalid name or when the queue does not exist.
 * @note Existing descriptors remain usable until closed. The queue storage is
 *       released after it is unlinked and its last descriptor is closed.
 *       This function is task-context only.
 */
int mq_unlink(const char * name);

/**
 * @brief Read the attributes of a message queue.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param mqstat Output attribute structure; it must be non-NULL.
 * @return 0 on success, or -1 on failure. errno is set to EBADF for an
 *         invalid descriptor; a NULL mqstat is invalid.
 * @note This function is task-context only and must not be called from an
 *       interrupt handler.
 */
int mq_getattr(mqd_t mqdes, struct mq_attr * mqstat);

/**
 * @brief Update the flags of a message queue and optionally return old values.
 * @param mqdes Message queue descriptor returned by mq_open().
 * @param newattr New attributes. Only mq_flags is applied; it must be
 *                non-NULL. mq_maxmsg and mq_msgsize are unchanged.
 * @param oldattr Optional output receiving the previous attributes; may be
 *                NULL.
 * @return 0 on success, or -1 on failure. errno is set to EBADF for an
 *         invalid descriptor or EFAULT when newattr is NULL.
 * @note This function is task-context only and must not be called from an
 *       interrupt handler.
 */
int mq_setattr(mqd_t mqdes, const struct mq_attr *newattr, struct mq_attr *oldattr);

#ifdef __cplusplus
}
#endif

#endif /* _MQUEUE_H_ */
