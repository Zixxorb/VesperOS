# Post-build-setup: for the project's own sources only (ours and MeshCore's, not the libraries),
# the name SPIFFS means the data partition's filesystem, LittleFS (src/tdeck/tdeck_platform.h).
Import("projenv")  # type: ignore
projenv.Append(CPPDEFINES=["VESPER_FS_REDIRECT"])  # type: ignore
