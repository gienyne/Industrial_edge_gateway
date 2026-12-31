cmake_minimum_required(VERSION 3.15)
project(IndustrialEdgeGateway)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PahoMqttCpp CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(protobuf CONFIG REQUIRED)
find_package(open62541pp CONFIG REQUIRED)

set(PROTO_FILE "${CMAKE_CURRENT_SOURCE_DIR}/proto/sparkplug_b.proto")

add_executable(gateway 
src/main.cpp
src/ESP32Connector.cpp
src/OpcUaConnector.cpp
src/ConfigLoader.cpp
src/MqttMapping.cpp
src/SparkplugEncoder.cpp
src/Gatewayapplication.cpp
src/Mqttpublisher.cpp
src/BdSeqManager.cpp
${PROTO_FILE}
)

protobuf_generate(TARGET gateway LANGUAGE cpp)

target_include_directories(gateway PRIVATE include 
${CMAKE_CURRENT_BINARY_DIR}
${CMAKE_CURRENT_BINARY_DIR}/gateway.dir/Debug
)

if(WIN32)
    target_compile_definitions(gateway PRIVATE PAHO_MQTTPP_IMPORTS)
endif()

if(WIN32)
    target_link_libraries(gateway PRIVATE PahoMqttCpp::paho-mqttpp3-shared)

else()
    target_link_libraries(gateway PRIVATE PahoMqttCpp::paho-mqttpp3)
endif()


target_link_libraries(gateway PRIVATE nlohmann_json::nlohmann_json
protobuf::libprotobuf
open62541pp::open62541pp
)

# Unit tests for the configuration loader
enable_testing()

add_executable(test_config_loader
    tests/test_config_loader.cpp
    src/ConfigLoader.cpp
    src/MqttMapping.cpp
)

target_include_directories(test_config_loader PRIVATE
    include
)

target_link_libraries(test_config_loader PRIVATE
    nlohmann_json::nlohmann_json
    protobuf::libprotobuf
)

add_test(
    NAME ConfigLoaderTests
    COMMAND test_config_loader
)


# Unit tests for MQTT mapping
add_executable(test_mqtt_mapping
    tests/test_mqtt_mapping.cpp
    src/MqttMapping.cpp
)

target_include_directories(test_mqtt_mapping PRIVATE
    include
)

target_link_libraries(test_mqtt_mapping PRIVATE
    nlohmann_json::nlohmann_json
)

add_test(
    NAME MqttMappingTests
    COMMAND test_mqtt_mapping
)