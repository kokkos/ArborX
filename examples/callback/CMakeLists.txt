add_executable(ArborX_Example_Callback.exe example_callback.cpp)
target_link_libraries(ArborX_Example_Callback.exe ArborX::ArborX)
add_test(NAME ArborX_Example_Callback COMMAND ArborX_Example_Callback.exe)



get_target_property(runtime
    ArborX_Example_Callback.exe 
    MSVC_RUNTIME_LIBRARY
)

message(STATUS "************************** ArborX_Example_Callback.exe  Runtime: ${runtime}")