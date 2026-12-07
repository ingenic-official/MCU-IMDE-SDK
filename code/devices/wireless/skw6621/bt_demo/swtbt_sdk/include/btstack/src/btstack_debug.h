/* Copyright (C) 2026 SeekwaveTech */

/**
 * @title Debug Messages
 *
 * Allow to funnel debug and error messages. 
 *
 */

#ifndef DEBUG_H
#define DEBUG_H

#include "btstack_config.h"
#include "btstack_defines.h"
#include "hci_dump.h"

#if defined __cplusplus
extern "C" {
#endif

#ifdef __AVR__
#include <avr/pgmspace.h>
#endif

#ifdef HAVE_ASSERT
#ifndef swtbt_stack_assert
#include <assert.h>
#endif
#endif

// fallback to __FILE__ for untagged files
#ifndef BTSTACK_FILE__
#define BTSTACK_FILE__ __FILE__
#endif

// map swtbt_stack_assert to test_assert
#ifdef UNIT_TEST_ASSERT
void test_assert(bool condition);
#define swtbt_stack_assert test_assert
#else
#ifdef HAVE_ASSERT
// allow to override swtbt_stack_assert in btstack_config.h
#ifndef swtbt_stack_assert
// map to libc assert
#ifdef NDEBUG
#define swtbt_stack_assert(condition)  {(void)(condition);}
#else
#define swtbt_stack_assert(condition)  assert(condition)
#endif
#endif /* swtbt_stack_assert */
#else /* HAVE_ASSERT */
#ifdef ENABLE_BTSTACK_ASSERT
#include <stdnoreturn.h>
noreturn void swtbt_stack_assert_failed(const char * file, uint16_t line_nr);
#ifndef swtbt_stack_assert
// use btstack macro that calls swtbt_stack_assert_failed() - provided by port
#define swtbt_stack_assert(condition)         if (condition) {} else { swtbt_stack_assert_failed(BTSTACK_FILE__, __LINE__);  }
#endif
#else /* ENABLE_BTSTACK_ASSERT */
// asserts off
#define swtbt_stack_assert(condition)         {(void)(condition);}
#endif /* swtbt_stack_assert */
#endif /* HAVE_ASSERT */
#endif /* UNIT_TEST_ASSERT */

 // mark code that should not be reached. Similar to assert, but mapped to NOP for coverage
#ifdef UNIT_TEST
#define swtbt_stack_unreachable()
#else
#define swtbt_stack_unreachable() swtbt_stack_assert(false)
#endif

// allow to provide port specific printf
#ifndef BTSTACK_PRINTF
#ifdef __AVR__
#define BTSTACK_PRINTF(format, ...)          printf_P(PSTR(format), ## __VA_ARGS__)
#else
#define BTSTACK_PRINTF(...)          printf( __VA_ARGS__)
#endif
#endif

#ifdef __AVR__
#define HCI_DUMP_LOG_PRINTF(log_level, format, ...) hci_dump_log_P(log_level, PSTR("%S.%u: " format), PSTR(BTSTACK_FILE__), __LINE__, ## __VA_ARGS__)
#define HCI_DUMP_LOG_PUTS(log_level, format)        hci_dump_log_P(log_level, PSTR("%S.%u: " format), PSTR(BTSTACK_FILE__), __LINE__)
#else
#define HCI_DUMP_LOG_PRINTF(log_level, format, ...) hci_dump_log(log_level, "%s.%u: " format, BTSTACK_FILE__, __LINE__, ## __VA_ARGS__)
#define HCI_DUMP_LOG_PUTS(log_level, format)        hci_dump_log(log_level, "%s.%u: " format, BTSTACK_FILE__, __LINE__);
#endif

#ifdef _MSC_VER

// original version that requires GNU Macro extensions, but works with Visual Studio 2022

#define HCI_DUMP_LOG HCI_DUMP_LOG_PRINTF

#ifdef ENABLE_LOG_DEBUG
#define log_debug(format, ...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_DEBUG, format,  ## __VA_ARGS__)
#else
#define log_debug(...) (void)(0)
#endif

#ifdef ENABLE_LOG_INFO
#define log_info(format, ...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_INFO, format,  ## __VA_ARGS__)
#else
#define log_info(...) (void)(0)
#endif

#ifdef ENABLE_LOG_ERROR
#define log_error(format, ...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_ERROR, format,  ## __VA_ARGS__)
#else
#define log_error(...) (void)(0)
#endif

#else  /* _MSC_VER */

// C99 Pedantic version - does not work for Visual Studio 2022

#define GET_LOGGER_TYPE_FOR_ARG_COUNT( _1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, NAME, ... ) NAME

#define HCI_DUMP_LOG( ... ) GET_LOGGER_TYPE_FOR_ARG_COUNT(__VA_ARGS__, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PRINTF, HCI_DUMP_LOG_PUTS, UNUSED)( __VA_ARGS__ )

#ifdef ENABLE_LOG_DEBUG
#define log_debug(...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_DEBUG, __VA_ARGS__)
#else
#define log_debug(...) (void)(0)
#endif

#ifdef ENABLE_LOG_INFO
#define log_info(...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_INFO, __VA_ARGS__)
#else
#define log_info(...) (void)(0)
#endif

#ifdef ENABLE_LOG_ERROR
#define log_error(...)  HCI_DUMP_LOG(HCI_DUMP_LOG_LEVEL_ERROR, __VA_ARGS__)
#else
#define log_error(...) (void)(0)
#endif

#endif /* _MSC_VER */

/**
 * @Brief If ENABLE_PRINTF_TO_LOG is defined, printf is replaced by log_print,
 *        which causes the message to get logged into the packet log.
 *        In addition, it will also printed to the console via vprintf
 */
#ifdef ENABLE_PRINTF_TO_LOG
// stdio.h needs to be included before it gets redefined
#include <stdio.h>
#define printf(...) hci_dump_log(HCI_DUMP_LOG_LEVEL_PRINT, __VA_ARGS__)
#endif

/* API_START */

/** 
 * @brief Log Security Manager key via log_info
 * @param name
 * @param key to log
 */
void log_info_key(const char * name, sm_key_t key);

/**
 * @brief Hexdump via log_info
 * @param data
 * @param size
 */
void log_info_hexdump(const void *data, int size);

/**
 * @brief Hexdump via log_debug 
 * @param data
 * @param size
 */
void log_debug_hexdump(const void *data, int size);

/* API_END */

#if defined __cplusplus
}
#endif

#endif // DEBUG_H
