// SPDX-License-Identifier: GPL-3.0-or-later
package com.billmongan.galena.companion

import java.time.LocalDate
import kotlin.math.*

internal data class Look(val time: Double, val el: Double, val az: Double)
internal data class Pass(val rise: Look, val peak: Look, val set: Look)

private fun String.checkLine(number: Int) {
    require(length == 69 && startsWith("$number ") && all { it in ' '..'~' }) {
        "Expected a 69-character TLE line $number."
    }
    val sum = take(68).sumOf { it.digitToIntOrNull() ?: if (it == '-') 1 else 0 }
    require(last().digitToIntOrNull() == sum % 10) { "TLE checksum failed on line $number." }
}

internal fun parseElements(text: String): List<Orbit> {
    val lines = text.removePrefix("\uFEFF").lineSequence().filter { it.isNotBlank() }.iterator()
    val entries = mutableListOf<Orbit>()
    while (lines.hasNext()) {
        val first = lines.next()
        val named = !first.startsWith("1 ")
        val name = if (named) first.removePrefix("0 ").trim() else ""
        require(!named || (name.length in 1..80 && !first.startsWith("2 ") && lines.hasNext()))
        val a = if (named) lines.next() else first
        a.checkLine(1)
        require(lines.hasNext()) { "Missing TLE line 2." }
        val b = lines.next()
        b.checkLine(2)
        val id = a.substring(2, 7)
        require(id.matches(Regex("[0-9A-HJ-NP-Z][0-9]{4}")) && b.substring(2, 7) == id) {
            "Invalid or mismatched catalog numbers."
        }
        require(a.substring(18, 32).matches(Regex("[0-9]{5}\\.[0-9]{8}")))
        val year = a.substring(18, 20).toInt().let { it + if (it < 57) 2000 else 1900 }
        val jan = LocalDate.of(year, 1, 1)
        val day = a.substring(20, 32).toDouble()
        require(day >= 1 && day < jan.lengthOfYear() + 1)
        val epoch = (jan.toEpochDay() + day - 1) * 86400
        val drag = a.substring(53, 61)
        require(drag.matches(Regex("[ +\\-][0-9]{5}[+-][0-9]")))
        val bstar = (drag[0] + "0." + drag.substring(1, 6) + "e" + drag.takeLast(2)).trim().toDouble()
        fun angle(i: Int): Double {
            val field = b.substring(i, i + 8).trim()
            require(field.matches(Regex("[0-9]{1,3}\\.[0-9]{4}")))
            val degrees = field.toDouble()
            require(if (i == 8) degrees <= 180 else degrees < 360)
            return Math.toRadians(degrees)
        }
        val motion = b.substring(52, 63).trim()
        require(motion.matches(Regex("[0-9]{1,2}\\.[0-9]{8}")) && motion.toDouble() > 0)
        require(b.substring(26, 33).all { it in '0'..'9' })
        entries += Orbit(name.ifEmpty { id }, epoch, bstar, angle(8), angle(17),
            b.substring(26, 33).toInt() / 1e7, angle(34), angle(43), motion.toDouble() * PI / 720)
    }
    require(entries.isNotEmpty()) { "No TLE pairs found." }
    return entries
}

// WGS-72 near-Earth SGP4. Spacetrack Report 3 with Vallado et al. (2006)
// corrections. Distances in Earth radii, angles in radians, time in minutes.
private const val R = 6378.135
private const val J2 = 0.001082616
private const val J3 = -0.00000253881
private const val J4 = -0.00000165597
private val xke = 60 / sqrt(R.pow(3) / 398600.8)

internal class Orbit(
    val name: String, val epoch: Double, private val drag: Double, private val inc: Double,
    private val node: Double, private val e: Double, private val arg: Double,
    private val mean: Double, motion: Double,
) {
    fun stale(now: Double) = abs(now - epoch) > 14 * 86400

    private val c = cos(inc)
    private val s = sin(inc)
    private val q = c * c
    private val f = 3 * q - 1
    private val beta2 = 1 - e * e
    private val beta = sqrt(beta2)
    private val n: Double
    private val a: Double
    private val simple: Boolean

    init {
        val ak = (xke / motion).pow(2.0 / 3)
        val k = 0.75 * J2 * f / (beta * beta2)
        val d = k / (ak * ak)
        val corrected = ak * (1 - d * (1.0 / 3 + d * (1 + 134.0 / 81 * d)))
        n = motion / (1 + k / corrected.pow(2))
        require(2 * PI / n < 225) { "Deep space orbits (225 minutes or longer) are unsupported." }
        a = (xke / n).pow(2.0 / 3)
        require(a * (1 - e) > 1) { "Orbit intersects Earth." }
        simple = (a * (1 - e) - 1) * R < 220
    }

    // Atmospheric drag. Lower the reference height for perigees under 156 km.
    private val height = ((a * (1 - e) - 1) * R - 78).coerceIn(20.0, 78.0)
    private val surface = 1 + height / R
    private val inv = 1 / (a - surface)
    private val eta = a * e * inv
    private val h = eta * eta
    private val u = e * eta
    private val psi = abs(1 - h)
    private val coef = ((120 - height) * inv / R).pow(4)
    private val scale = coef / psi.pow(3.5)
    private val c1 = drag * scale * n * (a * (1 + 1.5 * h + u * (4 + h)) +
        0.375 * J2 * inv / psi * f * (8 + 3 * h * (8 + h)))
    private val c4 = 2 * n * scale * a * beta2 * (eta * (2 + 0.5 * h) + e * (0.5 + 2 * h) -
        J2 * inv / (a * psi) * (-3 * f * (1 - 2 * u + h * (1.5 - 0.5 * u)) +
            0.75 * (1 - q) * (2 * h - u * (1 + h)) * cos(2 * arg)))
    private val c5 = 2 * scale * a * beta2 * (1 + 2.75 * (h + u) + u * h)
    private val d2 = 4 * a * inv * c1 * c1
    private val d3 = (17 * a + surface) * d2 * inv * c1 / 3
    private val d4 = d2 * inv * inv * c1 * c1 * a * (221 * a + 31 * surface) / 6

    // Secular rates for mean anomaly, perigee and ascending node.
    private val p2 = (a * beta2).pow(-2)
    private val k1 = 1.5 * J2 * p2 * n
    private val k2 = 0.5 * k1 * J2 * p2
    private val k3 = -0.46875 * J4 * p2 * p2 * n
    private val mdot = n + 0.5 * k1 * beta * f + k2 * beta * (13 - 78 * q + 137 * q * q) / 16
    private val wdot = 0.5 * k1 * (5 * q - 1) + k2 * (7 - 114 * q + 395 * q * q) / 16 +
        k3 * (3 - 36 * q + 49 * q * q)
    private val ndot = c * (-k1 + 0.5 * k2 * (4 - 19 * q) + 2 * k3 * (3 - 7 * q))

    /** TEME position in kilometers, t minutes from the element epoch. */
    fun position(t: Double): DoubleArray {
        val t2 = t * t
        val m0 = mean + mdot * t
        var m = m0
        var w = arg + wdot * t
        val ascending = node + ndot * t - 3.5 * beta2 * k1 * c * c1 * t2
        var size = 1 - c1 * t
        var loss = drag * c4 * t
        var shift = 1.5 * c1 * t2
        if (!simple) {
            if (e > 1e-4) {
                val delta = -2 * drag * coef * inv * J3 / J2 * n * s * cos(arg) * t / e -
                    2 * coef * drag / (3 * u) * ((1 + eta * cos(m0)).pow(3) - (1 + eta * cos(mean)).pow(3))
                m += delta
                w -= delta
            }
            size -= t2 * (d2 + t * (d3 + t * d4))
            loss += drag * c5 * (sin(m) - sin(mean))
            val t3 = d2 + 2 * c1 * c1
            val t4 = (3 * d3 + c1 * (12 * d2 + 10 * c1 * c1)) / 4
            val t5 = (3 * d4 + 12 * c1 * d3 + 6 * d2 * d2 + 15 * c1 * c1 * (2 * d2 + c1 * c1)) / 5
            shift += t2 * t * (t3 + t * (t4 + t * t5))
        }
        val axis = a * size * size
        require(size > 0 && e - loss >= -0.001 && e - loss < 1) { "Elements no longer usable." }
        val ecc = max(1e-6, e - loss)
        val longPeriod = -0.5 * J3 / J2 * s / (axis * (1 - ecc * ecc))
        val ax = ecc * cos(w)
        val ay = ecc * sin(w) + longPeriod
        val longitude = (m + n * shift + w +
            longPeriod * (3 + 5 * c) * ax / (2 * max(1.5e-12, 1 + c))) % (2 * PI)

        var anomaly = longitude
        for (i in 1..10) {
            val step = (longitude - anomaly + ax * sin(anomaly) - ay * cos(anomaly)) /
                (1 - ax * cos(anomaly) - ay * sin(anomaly))
            anomaly += step.coerceIn(-0.95, 0.95)
            if (abs(step) < 1e-12) break
        }
        val b = sqrt(1 - ax * ax - ay * ay)
        val r = axis * (1 - ax * cos(anomaly) - ay * sin(anomaly))
        val corr = (ax * sin(anomaly) - ay * cos(anomaly)) / (1 + b)
        val phase = atan2(sin(anomaly) - ay - ax * corr, cos(anomaly) - ax + ay * corr)
        val p = axis * b * b
        val j = J2 / (2 * p * p)
        val radius = r * (1 - 1.5 * j * b * f) + 0.5 * j * p * (1 - q) * cos(2 * phase)
        require(radius >= 1 && radius.isFinite()) { "Orbit decayed or elements unusable." }
        val angle = phase - 0.25 * j * (7 * q - 1) * sin(2 * phase)
        val ra = ascending + 1.5 * j * c * sin(2 * phase)
        val tilt = inc + 1.5 * j * c * s * cos(2 * phase)
        val x = radius * R * cos(angle)
        val y = radius * R * sin(angle)
        return doubleArrayOf(x * cos(ra) - y * cos(tilt) * sin(ra),
            x * sin(ra) + y * cos(tilt) * cos(ra), y * sin(tilt))
    }

    fun passes(lat: Double, lon: Double, start: Double): List<Pass> {
        require(lat in -90.0..90.0 && lon in -180.0..180.0 && start.isFinite()) {
            "Latitude must be -90 to 90 and longitude -180 to 180."
        }
        val phi = Math.toRadians(lat)
        val north = sin(phi)
        val flat = cos(phi)
        val e2 = 0.00669437999014 // WGS-84 observer at sea level.
        val normal = 6378.137 / sqrt(1 - e2 * north * north)
        fun look(time: Double): Look {
            val (x, y, z) = position((time - epoch) / 60)
            val days = time / 86400 - 10957.5
            val centuries = days / 36525
            val sidereal = 280.46061837 + 360.98564736629 * days +
                centuries * centuries * (0.000387933 - centuries / 38710000)
            val theta = Math.toRadians((sidereal + lon) % 360)
            val east = y * cos(theta) - x * sin(theta)
            val radial = x * cos(theta) + y * sin(theta) - normal * flat
            val polar = z - normal * (1 - e2) * north
            val up = radial * flat + polar * north
            val along = polar * flat - radial * north
            return Look(time, Math.toDegrees(atan2(up, hypot(east, along))),
                (Math.toDegrees(atan2(east, along)) + 360) % 360)
        }

        fun horizon(left: Double, rising: Boolean): Look {
            var lo = left
            var hi = left + 10
            repeat(12) {
                val mid = (lo + hi) / 2
                if ((look(mid).el >= 0) == rising) hi = mid else lo = mid
            }
            return look((lo + hi) / 2)
        }

        fun highest(rise: Look, set: Look): Look {
            var lo = rise.time
            var hi = set.time
            repeat(28) {
                val third = (hi - lo) / 3
                if (look(lo + third).el < look(hi - third).el) lo += third else hi -= third
            }
            return look((lo + hi) / 2)
        }

        val result = mutableListOf<Pass>()
        var previous = look(start)
        var rise: Look? = null
        val end = start + 86400
        // Allow a final rise just before the cutoff to finish after it.
        for (step in 1..(86400 + 225 * 60) / 10) {
            val next = look(start + step * 10)
            if (previous.el < 0 && next.el >= 0) rise = horizon(previous.time, true)
            if (rise != null && next.el < 0) {
                val set = horizon(previous.time, false)
                result += Pass(rise, highest(rise, set), set)
                rise = null
            }
            if (next.time >= end && rise == null) break
            previous = next
        }
        return result
    }
}
