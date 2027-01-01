#include "ConfigLoader.h"
#include "MqttMapping.h"
#include <vector>
#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace
{

    constexpr const char* DefaultCertificatePath = "certs/gateway_cert.der";
    constexpr const char* DefaultPrivateKeyPath = "certs/gateway_key.pem";

    /**
     * @brief Converts a string representation into a MetricDataType.
     *
     * @param value Data type name read from the JSON configuration.
     * @param context Configuration path used to provide a meaningful error message.
     * @return The corresponding MetricDataType.
     *
     * @throws std::runtime_error If the data type is unknown.
     */
    MetricDataType parseDataType(const std::string& value, const std::string& context)
    {
        if (value == "Boolean") return MetricDataType::Boolean;
        if (value == "Integer") return MetricDataType::Integer;
        if (value == "UInt32")  return MetricDataType::UInt32;
        if (value == "Double")  return MetricDataType::Double;
        if (value == "String")  return MetricDataType::String;

        throw std::runtime_error("Unknown dataType \"" + value + "\" in " + context);
    }


    /**
     * @brief Ensures that a JSON value is an object.
     *
     * @param node JSON value to validate.
     * @param context Configuration path used in error messages.
     * @throws std::runtime_error If the value is not an object.
     */
    void requireObject(const nlohmann::json& node, const std::string& context)
    {
        if (!node.is_object()){
            throw std::runtime_error("Expected an object in " + context);
        }
    }


    /**
     * @brief Retrieves a required field from a JSON object.
     *
     * @param node JSON object containing the requested field.
     * @param key Name of the required field.
     * @param context Configuration path used to provide a meaningful error message.
     * @return Reference to the requested JSON value.
     * @throws std::runtime_error If the field is missing.
     */
    const nlohmann::json& require(const nlohmann::json& node, const char* key, const std::string& context)
    {
        requireObject(node, context);

        auto it = node.find(key);

        if (it == node.end()){
            throw std::runtime_error("Missing required field \"" + std::string(key) + "\" in " + context);
        }

        return *it;
    }

    /**
    * @brief Reads an optional string field.
    *
    * Returns the fallback value when the field is absent or null.
    * A field with another JSON type is rejected.
    *
    * @param node JSON object containing the field.
    * @param key Name of the optional field.
    * @param fallback Default value when the field is absent or null.
    * @param context Configuration path used in error messages.
    * @return Configured string or fallback value.
    */
    std::string optionalString(const nlohmann::json& node, const char* key, const std::string& fallback, const std::string& context)
    {
        requireObject(node, context);

        auto it = node.find(key);

        if (it == node.end() || it->is_null()){
            return fallback;
        }

        if (!it->is_string()){
            throw std::runtime_error("Field \"" + std::string(key) + "\" must be a string in " + context);
        }

        return it->get<std::string>();
    }


    void validateAuthentication(const std::string& value)
    {
        if(value != "Auto" &&
           value != "Anonymous" &&
           value != "Username")
        {
            throw std::runtime_error("Unknown OPC UA authentication method: " + value);
        }
    }


    std::vector<MqttMetricRule> parseMqttMetrics(const nlohmann::json& esp32)
    {
        const std::string context = "connectors.esp32.metrics";

        const auto& metricsJson = require(esp32, "metrics", "connectors.esp32");

        if (!metricsJson.is_array()){
            throw std::runtime_error("Field \"metrics\" must be an array in " + context);
        }

        std::vector<MqttMetricRule> rules;

        for (const auto& metricJson : metricsJson){

            requireObject(metricJson, context + "[]");

            MqttMetricRule rule;

            // Read the JSON array path. Empty means root-level field.
            std::string arrayPath = optionalString(metricJson, "arrayPath", "", context);
            rule.arrayPath = nlohmann::json::json_pointer(arrayPath);

            // Read the field containing the measurement.
            std::string field = require(metricJson, "field", context).get<std::string>();
            rule.field = nlohmann::json::json_pointer(field);

            // Read matching conditions.
            auto matchIt = metricJson.find("match");

            if (matchIt != metricJson.end()){

                if (!matchIt->is_object()){
                    throw std::runtime_error("Field \"match\" must be an object in " + context);
                }

                for (const auto& [key, value] : matchIt->items()){

                    if (!value.is_string()){
                        throw std::runtime_error("Match values must be strings in " + context);
                    }

                    rule.match[key] = value.get<std::string>();

                }

            }

            if (!rule.arrayPath.empty() && rule.match.empty()){
                throw std::runtime_error("Array mapping requires at least one match condition in " + context);
            }

            // Read resulting metric properties.
            rule.metricName = require(metricJson, "metricName", context).get<std::string>();

            if (rule.metricName.empty()){
                throw std::runtime_error("metricName must not be empty in " + context);
            }

            std::string dataType = require(metricJson, "dataType", context).get<std::string>();

            rule.dataType = parseDataType(dataType, context);

            rule.unit = optionalString(metricJson, "unit", "", context);

            rules.push_back(std::move(rule));

        }

        return rules;

    }

    /**
     * @brief Finds an optional connector configuration block.
     *
     * The complete "connectors" section and individual connector
     * blocks may be absent. A present block must be a JSON object.
     *
     * @param root Root JSON configuration.
     * @param connectorName Name of the connector block.
     * @return Pointer to the connector block, or nullptr if absent.
     * @throws std::runtime_error If a present section has an invalid type.
     */
    const nlohmann::json* findConnectorBlock(const nlohmann::json& root, const char* connectorName)
    {
        requireObject(root, "root");

        auto connectorsIt = root.find("connectors");

        if (connectorsIt == root.end() || connectorsIt->is_null()){
            return nullptr;
        }

        if (!connectorsIt->is_object()){
            throw std::runtime_error("Field \"connectors\" must be an object in root");
        }

        auto connectorIt = connectorsIt->find(connectorName);

        if (connectorIt == connectorsIt->end() || connectorIt->is_null()){
            return nullptr;
        }

        if (!connectorIt->is_object()){
            throw std::runtime_error("Connector \"" + std::string(connectorName) + "\" must be an object in connectors");
        }

        return &(*connectorIt);
    }

}



namespace config
{
    nlohmann::json loadFile(const std::string& path)
    {
        std::ifstream file(path);

        if (!file.is_open()){
            throw std::runtime_error("Could not open configuration file: " + path);
        }

        nlohmann::json root;
        try
        {
            file >> root;
        }
        catch (const nlohmann::json::parse_error& e)
        {
            throw std::runtime_error("Failed to parse configuration file " + path + ": " + e.what());
        }

        return root;
    }

    GatewayApplicationConfig parseGatewayConfig(const nlohmann::json& root)
    {
        requireObject(root, "root");

        const auto& gw = require(root, "gateway", "root");
        const auto& mqtt = require(gw, "mqtt", "gateway");
        const auto& sparkplug = require(gw, "sparkplug", "gateway");

        GatewayApplicationConfig config;

        config.mqttConfig.brokerAddress = require(mqtt, "brokerAddress", "gateway.mqtt").get<std::string>();
        config.mqttConfig.clientId      = require(mqtt, "clientId", "gateway.mqtt").get<std::string>();
        config.mqttConfig.bdSeqFilePath = mqtt.value("bdSeqFilePath", std::string("bdseq.dat"));

        config.encoderConfig.namespaceId = require(sparkplug, "namespaceId", "gateway.sparkplug").get<std::string>();
        config.encoderConfig.groupId     = require(sparkplug, "groupId", "gateway.sparkplug").get<std::string>();
        config.encoderConfig.edgeNodeId  = require(sparkplug, "edgeNodeId", "gateway.sparkplug").get<std::string>();

        config.discoveryWindow = std::chrono::milliseconds(gw.value("discoveryWindowMs", 3000));
        config.deviceTimeout   = std::chrono::milliseconds(gw.value("deviceTimeoutMs", 15000));

        return config;
    }

    std::optional<ESP32ConnectorConfig> parseEsp32Config(const nlohmann::json& root)
    {
        const auto* esp32 = findConnectorBlock(root, "esp32");

        if (esp32 == nullptr){
            return std::nullopt;
        }

        ESP32ConnectorConfig config;
        config.deviceId      = require(*esp32, "deviceId", "connectors.esp32").get<std::string>();
        config.brokerAddress = require(*esp32, "brokerAddress", "connectors.esp32").get<std::string>();
        config.topicFilter   = require(*esp32, "topicFilter", "connectors.esp32").get<std::string>();

        config.metrics = parseMqttMetrics(*esp32);

        return config;
    }

    std::optional<OpcUaConnectorConfig> parseOpcUaConfig(const nlohmann::json& root)
    {
        const auto* opcua = findConnectorBlock(root, "opcua");

        if (opcua == nullptr){
            return std::nullopt;
        }

        const auto& sourcesJson = require(*opcua, "sources", "connectors.opcua");

        if (!sourcesJson.is_array()){
            throw std::runtime_error("Field \"sources\" must be an array in connectors.opcua");
        }

        OpcUaConnectorConfig config;

        for (const auto& sourceJson : sourcesJson)
        {
            requireObject(sourceJson, "connectors.opcua.sources[]");

            OpcUaSourceConfig source;
            source.endpoint        = require(sourceJson, "endpoint", "connectors.opcua.sources[]").get<std::string>();
            source.deviceId        = require(sourceJson, "deviceId", "connectors.opcua.sources[]").get<std::string>();
            source.securityMode = optionalString(sourceJson, "securityMode", "SignAndEncrypt", "connectors.opcua.sources[]");
            source.securityPolicy = optionalString(sourceJson, "securityPolicy", "Auto", "connectors.opcua.sources[]");
            source.authentication = optionalString(sourceJson, "authentication", "Auto", "connectors.opcua.sources[]");
            validateAuthentication(source.authentication);
            source.username = optionalString(sourceJson, "username", "", "connectors.opcua.sources[]");
            source.password = optionalString(sourceJson, "password", "", "connectors.opcua.sources[]");
            source.certificatePath = optionalString(sourceJson, "certificatePath", DefaultCertificatePath, "connectors.opcua.sources[]");
            source.privateKeyPath = optionalString(sourceJson, "privateKeyPath", DefaultPrivateKeyPath, "connectors.opcua.sources[]");

            const auto& metricsJson = require(sourceJson, "metrics", "connectors.opcua.sources[]");

            if (!metricsJson.is_array())
            {
                throw std::runtime_error("Field \"metrics\" must be an array in connectors.opcua.sources[]");
            }

            for (const auto& metricJson : metricsJson)
            {
                requireObject(metricJson, "connectors.opcua.sources[].metrics[]");

                OpcUaMetricConfig metric;
                metric.nodeId     = require(metricJson, "nodeId", "connectors.opcua.sources[].metrics[]").get<std::string>();
                metric.metricName = require(metricJson, "metricName", "connectors.opcua.sources[].metrics[]").get<std::string>();
                metric.unit = optionalString(metricJson, "unit", "", "connectors.opcua.sources[].metrics[]");

                std::string dataTypeStr = require(metricJson, "dataType", "connectors.opcua.sources[].metrics[]").get<std::string>();
                metric.dataType = parseDataType(dataTypeStr, "connectors.opcua.sources[].metrics[" + metric.metricName + "]");

                source.metrics.push_back(std::move(metric));
            }

            config.sources.push_back(std::move(source));
        }

        return config;
    }
}