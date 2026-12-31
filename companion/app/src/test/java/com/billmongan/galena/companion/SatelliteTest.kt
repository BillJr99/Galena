package com.billmongan.galena.companion

import org.junit.Assert.*
import org.junit.Test

class SatelliteTest {
    // Vallado et al., SGP4-VER.TLE and tcppver.out, satellite 00005.
    private val tle = """Vanguard
1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753
2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667"""

    @Test fun verificationPositionsInKilometers() {
        val orbit = parseElements(tle).single()
        assertEquals(962131819.73358, orbit.epoch, 0.001)
        assertArrayEquals(doubleArrayOf(7022.465293, -1400.082968, 0.039952), orbit.position(0.0), 0.001)
        assertArrayEquals(doubleArrayOf(-7154.031202, -3783.176825, -3536.194123), orbit.position(360.0), 0.001)
        assertArrayEquals(doubleArrayOf(-7134.593401, 6531.686413, 3260.271865), orbit.position(720.0), 0.001)
    }

    @Test fun skyfieldFirstPass() {
        // EarthSatellite.find_events at 40 N 75 W, sea level, starting at epoch.
        val orbit = parseElements(tle).single()
        val p = orbit.passes(40.0, -75.0, orbit.epoch).first()
        assertEquals(1645.34, p.rise.time - orbit.epoch, 2.0)
        assertEquals(2946.60, p.peak.time - orbit.epoch, 2.0)
        assertEquals(4553.57, p.set.time - orbit.epoch, 2.0)
        assertEquals(47.39, p.peak.el, 0.1)
        assertEquals(281.59, p.rise.az, 0.1)
        assertEquals(210.76, p.peak.az, 0.2)
        assertEquals(140.51, p.set.az, 0.1)
    }

    @Test fun neverRisesAtNorthPole() {
        val orbit = parseElements(tle).single()
        assertTrue(orbit.passes(90.0, 0.0, orbit.epoch).isEmpty())
    }

    @Test fun eitherChecksumInvalidatesWholeFile() {
        for (bad in listOf(tle.dropLast(1) + "8", tle.replace("4753", "4754"))) {
            assertThrows(IllegalArgumentException::class.java) { parseElements("$tle\n$bad") }
        }
    }

    @Test fun deepSpaceIsExplicit() {
        val geo = tle.replace("10.82419157413667", " 1.00270000413660")
        val line = geo.substringAfterLast('\n').take(68)
        val check = line.filter { it.isDigit() }.sumOf { it.digitToInt() } % 10
        val error = assertThrows(IllegalArgumentException::class.java) { parseElements(geo.dropLast(1) + check) }
        assertTrue(error.message.orEmpty().contains("deep space", ignoreCase = true))
    }

    @Test fun namesOptionalAndAgeBoundaryExact() {
        val pair = tle.substringAfter('\n')
        val orbits = parseElements("0 $tle\n\n$pair\n")
        assertEquals(listOf("Vanguard", "00005"), orbits.map { it.name })
        val v = orbits.first()
        assertFalse(v.stale(v.epoch + 14 * 86400))
        assertTrue(v.stale(v.epoch + 14 * 86400 + 1))
    }

    @Test fun invalidFileOrCoordinatesFail() {
        for (bad in listOf("", "name", tle.dropLast(1), tle.replace("2 00005", "2 00014"),
            tle.replace("34.2682", "34x2682"), "$tle\nextra")) {
            assertThrows(IllegalArgumentException::class.java) { parseElements(bad) }
        }
        val v = parseElements(tle).single()
        assertThrows(IllegalArgumentException::class.java) { v.passes(Double.NaN, 0.0, v.epoch) }
        assertThrows(IllegalArgumentException::class.java) { v.passes(0.0, 181.0, v.epoch) }
    }

    @Test fun fileReadIsBoundedAndAtomic() {
        val previous = readElements(tle.byteInputStream())
        var current = previous
        for (bad in listOf(("$tle\n" + tle.dropLast(1)).toByteArray(), ByteArray(1024 * 1024 + 1))) {
            assertThrows(IllegalArgumentException::class.java) { current = readElements(bad.inputStream()) }
            assertSame(previous, current)
        }
    }
}
