
#include "ConfigLoader.h"

#include <functional>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace
{
    int testsPassed = 0;
    int testsFailed = 0;

    void check(bool condition, const std::string& testName)
    {
        if (condition)
        {
            ++testsPassed;
            std::cout << "[PASS] " << testName << '\n';
        }
        else
        {
            ++testsFailed;
            std::cerr << "[FAIL] " << testName << '\n';
        }
    }

    bool throwsWithMessage(
        const std::function<void()>& operation,
        const std::string& expectedMessage)
    {
        try
        {
            operation();
        }
        catch (const std::exception& e)
        {
            return std::string(e.what()).find(expectedMessage) != std::string::npos;
        }

        return false;
    }

    nlohmann::json gatewayRoot()
    {
        return nlohmann::json{
            {"gateway", {
                {"mqtt", {
                    {"brokerAddress", "tcp://localhost:1883"},
                    {"clientId", "test-gateway"}
                }},
                {"sparkplug", {
                    {"namespaceId", "spBv1.0"},
                    {"groupId", "TestGroup"},
                    {"edgeNodeId", "TestGateway"}
                }}
            }}
        };
    }

    void testEsp32Configured()
    {
        nlohmann::json root = {
            {"connectors", {
                {"esp32", {
                    {"deviceId", "esp32-test"},
                    {"brokerAddress", "tcp://localhost:1883"},
                    {"topicFilter", "raw/+"},
                    {"metrics", nlohmann::json::array({
                        {
                            {"arrayPath", "/readings"},
                            {"match", {
                                {"type", "DHT11"}
                            }},
                            {"field", "/temperature"},
                            {"metricName", "temperature"},
                            {"dataType", "Double"},
                            {"unit", "C"}
                        }
                    })}
                }}
            }}
        };

        const auto result = config::parseEsp32Config(root);

        check(result.has_value(), "ESP32 configuration is parsed");

        check(result.has_value() && result->deviceId == "esp32-test","ESP32 device ID is correct");

        check(result.has_value() && result->metrics.size() == 1, "One MQTT mapping rule is loaded");

        if (result.has_value() && result->metrics.size() == 1){

            const auto& rule = result->metrics[0];

            check(rule.arrayPath == nlohmann::json::json_pointer("/readings"), "MQTT mapping array path is correct");

            check(rule.match.at("type") == "DHT11","MQTT mapping match condition is correct");

            check(rule.field == nlohmann::json::json_pointer("/temperature"),"MQTT mapping field is correct");

            check(rule.metricName == "temperature","MQTT mapping metric name is correct");

            check(rule.dataType == MetricDataType::Double,"MQTT mapping data type is correct");

            check(rule.unit == "C","MQTT mapping unit is correct");

        }

    }

    void testEsp32Absent()
    {
        auto root = gatewayRoot();

        const auto result = config::parseEsp32Config(root);

        check(!result.has_value(), "Missing ESP32 configuration is optional");
    }

    void testOpcUaAbsent()
    {
        auto root = gatewayRoot();

        const auto result = config::parseOpcUaConfig(root);

        check(!result.has_value(), "Missing OPC UA configuration is optional");
    }

    void testEmptyConnectors()
    {
        auto root = gatewayRoot();
        root["connectors"] = nlohmann::json::object();

        const auto esp32 = config::parseEsp32Config(root);
        const auto opcua = config::parseOpcUaConfig(root);

        check(!esp32.has_value() && !opcua.has_value(), "Empty connectors object is accepted");
    }

    void testConnectorsSectionAbsent()
    {
        auto root = gatewayRoot();

        const auto esp32 = config::parseEsp32Config(root);
        const auto opcua = config::parseOpcUaConfig(root);

        check(!esp32.has_value() && !opcua.has_value(), "Missing connectors section is accepted");
    }

    void testOpcUaConfigured()
    {
        auto root = gatewayRoot();

        root["connectors"]["opcua"] = {
            {"sources", nlohmann::json::array({
                {
                    {"endpoint", "opc.tcp://localhost:4840"},
                    {"deviceId", "test-device"},
                    {"metrics", nlohmann::json::array({
                        {
                            {"nodeId", "ns=2;s=Temperature"},
                            {"metricName", "Temperature"},
                            {"dataType", "Double"}
                        }
                    })}
                }
            })}
        };

        const auto result = config::parseOpcUaConfig(root);

        check(result.has_value(), "OPC UA configuration is parsed");

        check(result.has_value() && result->sources.size() == 1, "OPC UA source is read correctly");

        if (result.has_value() && !result->sources.empty())
        {
            const auto& source = result->sources.front();

            check(source.deviceId == "test-device", "OPC UA deviceId is read correctly");

            check(source.securityMode == "SignAndEncrypt", "Default OPC UA securityMode is applied");

            check(source.securityPolicy == "Auto", "Default OPC UA securityPolicy is Auto");

            check(source.authentication == "Auto", "Default OPC UA authentication is Auto");

            check(source.metrics.size() == 1, "OPC UA metric is read correctly");

            if (!source.metrics.empty())
            {
                check(source.metrics.front().unit.empty(), "Missing metric unit uses an empty default");
            }
        }
    }


    void testOpcUaExplicitSecurityPolicy()
    {
        auto root = gatewayRoot();

        root["connectors"]["opcua"] = {
            {"sources", nlohmann::json::array({
                {
                    {"endpoint", "opc.tcp://localhost:4840"},
                    {"deviceId", "test-device"},
                    {"securityMode", "Sign"},
                    {"securityPolicy", "Basic256Sha256"},
                    {"metrics", nlohmann::json::array()}
                }
            })}
        };

        const auto result = config::parseOpcUaConfig(root);

        check(result.has_value(), "OPC UA explicit security policy configuration is parsed");

        if (result.has_value() && !result->sources.empty()){

            const auto& source = result->sources.front();

            check(source.securityMode == "Sign", "Explicit OPC UA securityMode is loaded");

            check(source.securityPolicy == "Basic256Sha256","Explicit OPC UA securityPolicy is loaded");

        }

    }


    void testOpcUaExplicitAuthentication()
    {
        auto root = gatewayRoot();

        root["connectors"]["opcua"] = {
            {"sources", nlohmann::json::array({
                {
                    {"endpoint", "opc.tcp://localhost:4840"},
                    {"deviceId", "anonymous-device"},
                    {"authentication", "Anonymous"},
                    {"metrics", nlohmann::json::array()}
                },

                {
                    {"endpoint", "opc.tcp://localhost:4841"},
                    {"deviceId", "username-device"},
                    {"authentication", "Username"},
                    {"username", "test-user"},
                    {"password", "test-password"},
                    {"metrics", nlohmann::json::array()}
                }

            })}

        };

        const auto result = config::parseOpcUaConfig(root);

        check(result.has_value(), "Explicit OPC UA authentication configuration is parsed");

        if (result.has_value() && result->sources.size() == 2){

            check(result->sources[0].authentication == "Anonymous","Explicit Anonymous authentication is loaded");

            check(result->sources[1].authentication == "Username", "Explicit Username authentication is loaded");

            check(result->sources[1].username == "test-user","OPC UA username is loaded");

            check(result->sources[1].password == "test-password", "OPC UA password is loaded");

        }

    }

    void testOpcUaInvalidAuthentication()
    {
        auto root = gatewayRoot();

        root["connectors"]["opcua"] = {
            {"sources", nlohmann::json::array({
                {
                    {"endpoint", "opc.tcp://localhost:4840"},
                    {"deviceId", "test-device"},
                    {"authentication", "InvalidMethod"},
                    {"metrics", nlohmann::json::array()}
                }

            })}

        };

        check(throwsWithMessage([&root]() { config::parseOpcUaConfig(root); }, "Unknown OPC UA authentication method"), "Unknown OPC UA authentication method produces an error");

    }

    void testMissingRequiredField()
    {
        auto root = gatewayRoot();

        root["connectors"]["esp32"] = {
            {"brokerAddress", "tcp://localhost:1883"},
            {"topicFilter", "raw/+"}
        };

        check(throwsWithMessage([&root]() {config::parseEsp32Config(root);},"deviceId"), "Missing required ESP32 field produces an error");
    }

    void testInvalidMetricsType()
    {
        auto root = gatewayRoot();

        root["connectors"]["opcua"] = {
            {"sources", nlohmann::json::array({
                {
                    {"endpoint", "opc.tcp://localhost:4840"},
                    {"deviceId", "test-device"},
                    {"metrics", "not-an-array"}
                }
            })}
        };

        check(throwsWithMessage([&root]() {config::parseOpcUaConfig(root);}, "metrics"), "Invalid OPC UA metrics type produces an error");
    }
}

int main()
{
    testEsp32Configured();
    testEsp32Absent();
    testOpcUaAbsent();
    testEmptyConnectors();
    testConnectorsSectionAbsent();
    testOpcUaConfigured();
    testOpcUaExplicitSecurityPolicy();
    testOpcUaExplicitAuthentication();
    testOpcUaInvalidAuthentication();
    testMissingRequiredField();
    testInvalidMetricsType();

    std::cout << "\nTest results: " << testsPassed << " passed, " << testsFailed << " failed.\n";

    return testsFailed == 0 ? 0 : 1;
}
