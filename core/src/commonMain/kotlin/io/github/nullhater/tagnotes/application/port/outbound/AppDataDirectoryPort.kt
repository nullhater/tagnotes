package io.github.nullhater.tagnotes.application.port.outbound

fun interface AppDataDirectoryPort {
    fun getDataDirectory(): String
}
