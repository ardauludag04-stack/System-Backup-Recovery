cmake_minimum_required(VERSION 3.21)
project(SystemBackupRecoveryWorkspace LANGUAGES CXX)

# Compatibility entry point for users who configure from this historical folder.
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/.." "${CMAKE_BINARY_DIR}/project")
