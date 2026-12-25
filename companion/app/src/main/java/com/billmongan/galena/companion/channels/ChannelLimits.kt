package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject

/** The modes the shared channel file allows, in the order the format lists them. */
val MODES = listOf(
    "FM", "NFM", "AM", "WFM", "USB", "LSB", "CW", "DMR", "P25",
    "NXDN48", "NXDN96", "YSF", "M17", "DSTAR",
)

/** The power levels the shared channel file allows. */
val POWER = listOf("radio", "low", "mid", "high")

/** One transmit range, edges included. */
data class Band(val lowHz: Long, val highHz: Long)

/**
 * The limits a radio puts on a channel file. A caller supplies its own: name length, channel and zone counts, the
 * modes it has and the bands it may transmit on. [DEFAULT] is the format's own limit set, which allows no transmit
 * band, so a caller must supply one before [ChannelFile.lockTx] means anything.
 */
data class Limits(
    val format: String = "radio-channels",
    val version: Int = 1,
    val maxName: Int = 20,
    val maxChannels: Int = 2000,
    val maxZones: Int = 256,
    val modes: List<String>? = MODES,
    val bands: List<Band> = emptyList(),
) {
    companion object {
        val DEFAULT = Limits()

        /** The United States 2 m and 70 cm edges, included. An empty or missing list allows nothing. */
        val US_2M_70CM = listOf(Band(144_000_000L, 148_000_000L), Band(420_000_000L, 450_000_000L))

        /**
         * The DM-32's own limits. `src/chans.h` gives 14 name bytes, 4000 records and 128 zones, and `src/rf.c`
         * allows the ham bands only. `modes = null` means every mode the format has.
         */
        val DM32 = Limits(maxName = 14, maxChannels = 4000, maxZones = 128, modes = null, bands = US_2M_70CM)

        /** Reads a limits object, filling what it leaves out from [DEFAULT], as `{...LIMITS, ...limits}` does. */
        fun fromJson(obj: JSONObject?): Limits {
            val base = DEFAULT
            if (obj == null) return base
            return Limits(
                format = obj.optString("format", base.format),
                version = obj.optInt("version", base.version),
                maxName = obj.optInt("maxName", base.maxName),
                maxChannels = obj.optInt("maxChannels", base.maxChannels),
                maxZones = obj.optInt("maxZones", base.maxZones),
                modes = if (obj.isNull("modes")) null
                else obj.optJSONArray("modes")?.let { a -> (0 until a.length()).map { a.getString(it) } } ?: base.modes,
                bands = obj.optJSONArray("bands")?.let { a ->
                    (0 until a.length()).mapNotNull { i ->
                        val b = a.optJSONObject(i) ?: return@mapNotNull null
                        Band(b.optLong("lowHz"), b.optLong("highHz"))
                    }
                } ?: base.bands,
            )
        }
    }
}
