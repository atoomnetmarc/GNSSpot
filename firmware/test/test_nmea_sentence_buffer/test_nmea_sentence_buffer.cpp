/**
 * @file test_nmea_sentence_buffer.cpp
 * @brief Host-based unit tests for NmeaSentenceBuffer
 *
 * Verifies NMEA sentence detection, \r\n handling, overflow tracking,
 * and reset behavior. Pure state machine — no hardware or stubs required.
 *
 * @copyright 2026 Marc Ketel
 * SPDX-License-Identifier: Apache-2.0
 */

#include "NmeaSentenceBuffer.h"
#include <cstring>
#include <unity.h>

// -- Helpers ---------------------------------------------------------------

/// Feed a full string character by character; returns the first completed
/// sentence pointer or nullptr.
static const char *feedString(NmeaSentenceBuffer &buf, const char *s) {
    while (*s) {
        const char *r = buf.feed(*s++);
        if (r) {
            return r;
        }
    }
    return nullptr;
}

// -- Test 1: begin() initializes state -------------------------------------

void test_begin_initializes_state(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    // Overflow counter should start at 0
    TEST_ASSERT_EQUAL(0, buf.overflowCount());

    // Feed a char without completion — should return nullptr
    const char *r = buf.feed('$');
    TEST_ASSERT_NULL(r);
}

// -- Test 2: Sentence terminated by \r\n -----------------------------------

void test_sentence_with_crlf(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    const char *sentence = feedString(buf, "$GPGGA,123456,3723.2475,N,12158.3416,W,1,07,1.0,9.0,M,,,,0000*18\r\n");

    TEST_ASSERT_NOT_NULL(sentence);
    // No \r or \n in the cleaned sentence
    TEST_ASSERT_NULL(strchr(sentence, '\r'));
    TEST_ASSERT_NULL(strchr(sentence, '\n'));
    // Starts with $
    TEST_ASSERT_EQUAL_CHAR('$', sentence[0]);
}

// -- Test 3: Sentence terminated by \n only --------------------------------

void test_sentence_with_lf_only(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    const char *sentence = feedString(buf, "$GPGGA,123456,3723.2475,N,12158.3416,W,1,07,1.0,9.0,M,,,,0000*18\n");

    TEST_ASSERT_NOT_NULL(sentence);
    TEST_ASSERT_NULL(strchr(sentence, '\r'));
    TEST_ASSERT_NULL(strchr(sentence, '\n'));
    TEST_ASSERT_EQUAL_CHAR('$', sentence[0]);
}

// -- Test 4: Sentence terminated by bare \r --------------------------------

void test_sentence_with_cr_only(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    const char *sentence = feedString(buf, "$GPGGA,123456,3723.2475,N,12158.3416,W,1,07,1.0,9.0,M,,,,0000*18\r");

    TEST_ASSERT_NOT_NULL(sentence);
    TEST_ASSERT_NULL(strchr(sentence, '\r'));
    TEST_ASSERT_NULL(strchr(sentence, '\n'));
    TEST_ASSERT_EQUAL_CHAR('$', sentence[0]);
}

// -- Test 5: \r\n double-fire guard — only one sentence --------------------

void test_crlf_guard_single_sentence(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    int sentenceCount = 0;
    const char *input = "$GPGGA,123456\r\n";
    for (const char *p = input; *p; p++) {
        const char *r = buf.feed(*p);
        if (r && r[0] == '$') {
            sentenceCount++;
        }
    }

    // The \r triggers completion; the \n arrives after reset and produces
    // an empty string (no '$'), so only ONE real sentence is detected.
    TEST_ASSERT_EQUAL(1, sentenceCount);
}

// -- Test 6: Feed returns nullptr while accumulating -----------------------

void test_feed_returns_null_while_accumulating(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    TEST_ASSERT_NULL(buf.feed('$'));
    TEST_ASSERT_NULL(buf.feed('G'));
    TEST_ASSERT_NULL(buf.feed('P'));
    TEST_ASSERT_NULL(buf.feed('G'));
    TEST_ASSERT_NULL(buf.feed('G'));
    TEST_ASSERT_NULL(buf.feed('A'));
    TEST_ASSERT_NULL(buf.feed(','));

    // Still no terminator
    const char *r = buf.feed('1');
    TEST_ASSERT_NULL(r);

    // Now terminate
    r = buf.feed('\n');
    TEST_ASSERT_NOT_NULL(r);
    TEST_ASSERT_EQUAL_CHAR('$', r[0]);
}

// -- Test 7: Multiple sentences in sequence --------------------------------

void test_multiple_sentences(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    int count = 0;

    const char *input1 = "$GPGGA,1\r\n";
    for (const char *p = input1; *p; p++) {
        const char *r = buf.feed(*p);
        if (r && r[0] == '$') {
            count++;
        }
    }
    TEST_ASSERT_EQUAL(1, count);

    const char *input2 = "$GPRMC,2\r\n";
    for (const char *p = input2; *p; p++) {
        const char *r = buf.feed(*p);
        if (r && r[0] == '$') {
            count++;
        }
    }
    TEST_ASSERT_EQUAL(2, count);

    const char *input3 = "$GPGSV,3\n";
    for (const char *p = input3; *p; p++) {
        const char *r = buf.feed(*p);
        if (r && r[0] == '$') {
            count++;
        }
    }
    TEST_ASSERT_EQUAL(3, count);
}

// -- Test 8: reset() discards partial sentence -----------------------------

void test_reset_discards_partial(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    // Feed a partial sentence
    buf.feed('$');
    buf.feed('G');
    buf.feed('P');

    // Reset
    buf.reset();

    // Feed a new complete sentence — should work fine
    const char *sentence = feedString(buf, "$GPGGA,test\n");
    TEST_ASSERT_NOT_NULL(sentence);
    TEST_ASSERT_EQUAL_STRING("$GPGGA,test", sentence);
}

// -- Test 9: Buffer overflow increments counter ----------------------------

void test_buffer_overflow(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    TEST_ASSERT_EQUAL(0, buf.overflowCount());

    // Feed 130 characters without a terminator to trigger overflow
    for (int i = 0; i < 130; i++) {
        buf.feed('X');
    }

    TEST_ASSERT_GREATER_THAN(0, buf.overflowCount());

    // An overflow resets the buffer, but the characters fed after it remain.
    // Call reset() to discard them before feeding a new sentence.
    buf.reset();
    const char *sentence = feedString(buf, "$GPGGA,after_overflow\n");
    TEST_ASSERT_NOT_NULL(sentence);
    TEST_ASSERT_EQUAL_STRING("$GPGGA,after_overflow", sentence);
}

// -- Test 10: clearOverflowCount resets counter ----------------------------

void test_clear_overflow_count(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    // Trigger overflow
    for (int i = 0; i < 130; i++) {
        buf.feed('X');
    }
    TEST_ASSERT_GREATER_THAN(0, buf.overflowCount());

    buf.clearOverflowCount();
    TEST_ASSERT_EQUAL(0, buf.overflowCount());
}

// -- Test 11: Pointer validity — content persists until next feed ----------

void test_pointer_valid_until_next_feed(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    const char *s1 = feedString(buf, "$GPGGA,first\n");
    TEST_ASSERT_NOT_NULL(s1);
    TEST_ASSERT_EQUAL_STRING("$GPGGA,first", s1);

    // Pointer should still be valid (no feed since)
    TEST_ASSERT_EQUAL_STRING("$GPGGA,first", s1);

    // Feed another sentence — old pointer may be invalidated
    feedString(buf, "$GPRMC,second\n");

    // s1 is now stale (points to internal buffer) — not testing content,
    // just verifying the pattern doesn't crash
}

// -- Test 12: Single \n completes an empty sentence ------------------------

void test_newline_always_triggers(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    // Feed just a single \n after reset — should complete (return empty string)
    const char *r = buf.feed('\n');
    TEST_ASSERT_NOT_NULL(r);
    // Cleaned sentence is empty (only \n was stripped)
    TEST_ASSERT_EQUAL(0, strlen(r));
}

// -- Test 13: Bare \r completes a sentence, with the double-fire guard -----

void test_bare_cr_triggers_when_not_preceded_by_lf(void) {
    NmeaSentenceBuffer buf;
    buf.begin();

    // Feed a sentence with bare \r
    const char *sentence = feedString(buf, "$GPGGA,test\r");
    TEST_ASSERT_NOT_NULL(sentence);
    TEST_ASSERT_EQUAL_STRING("$GPGGA,test", sentence);
}

// --------------------------------------------------------------------------

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_begin_initializes_state);
    RUN_TEST(test_sentence_with_crlf);
    RUN_TEST(test_sentence_with_lf_only);
    RUN_TEST(test_sentence_with_cr_only);
    RUN_TEST(test_crlf_guard_single_sentence);
    RUN_TEST(test_feed_returns_null_while_accumulating);
    RUN_TEST(test_multiple_sentences);
    RUN_TEST(test_reset_discards_partial);
    RUN_TEST(test_buffer_overflow);
    RUN_TEST(test_clear_overflow_count);
    RUN_TEST(test_pointer_valid_until_next_feed);
    RUN_TEST(test_newline_always_triggers);
    RUN_TEST(test_bare_cr_triggers_when_not_preceded_by_lf);

    return UNITY_END();
}
