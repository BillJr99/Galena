package com.billmongan.galena.companion

/**
 * Owns the open [SerialPort] and the generation that says whether a late open still belongs to the
 * screen. No Android types, so the JVM test drives it with a fake port.
 *
 * A connect runs off the UI thread, so the screen can go away (or a second Connect can start) while
 * the open is in flight. [open] closes the port it replaces, and closes and drops a port whose
 * generation moved while it was opening. [cancel] moves the generation and closes the port, unless
 * an operation is running: a flash holds the port, so the close waits for [end].
 */
class PortConnector {
    var port: SerialPort? = null
        private set
    var generation = 0
        private set
    /** True while a flash or another port operation runs: [cancel] then leaves the port alone. */
    var busy = false
        private set
    /** Told when the published port changes, so the Compose screen can mirror it. */
    var listener: (SerialPort?) -> Unit = {}

    private var pendingClose = false

    fun begin() { busy = true }
    fun end() {
        busy = false
        if (pendingClose) { pendingClose = false; closePort() }
    }

    private fun publish(p: SerialPort?) { port = p; listener(p) }

    /** Drop the current port, closing it once. */
    fun closePort() { val p = port; port = null; p?.close(); if (p != null) listener(null) }

    /** A connect was superseded, or the screen went away. */
    fun cancel() {
        generation++
        if (busy) pendingClose = true else closePort()
    }

    /**
     * Open a new port and publish it. The port it replaces is closed. If the generation moved
     * while the open was running, the new port is closed and nothing is published.
     */
    fun open(open: () -> SerialPort?): SerialPort? {
        val gen = generation
        closePort()					// the port a new open replaces
        val p = open() ?: return null
        if (generation != gen) { p.close(); return null }
        publish(p)
        return p
    }
}
