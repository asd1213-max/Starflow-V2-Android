package com.example.quotafloat.data.security

import org.junit.Assert.assertEquals
import org.junit.Test

class KeyMaskingTest {
    @Test
    fun masksLongKey() {
        assertEquals("sk-****3456", KeyMasking.fingerprint("sk-1234567890abcdef3456"))
    }

    @Test
    fun hidesShortKey() {
        assertEquals("****", KeyMasking.fingerprint("short"))
    }

    @Test
    fun trimsWhitespace() {
        assertEquals("sk-****cdef", KeyMasking.fingerprint("  sk-1234567890abcdef  "))
    }
}
