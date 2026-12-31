#ifndef MQTTMAPPING_H
#define MQTTMAPPING_H

#include <map>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "Metric.h"

/**
 * @brief Describes how one field of an MQTT payload becomes a metric.
 */
struct MqttMetricRule
{
    // JSON array containing the element to search.
    // Empty means that the field is read directly from the root.
    nlohmann::json::json_pointer arrayPath;

    // Conditions used to identify the correct array element.
    std::map<std::string, std::string> match;

    // Field containing the measurement value.
    nlohmann::json::json_pointer field;

    // Resulting metric properties.
    std::string metricName;
    MetricDataType dataType;
    std::string unit;
};

/**
 * @brief Applies mapping rules to a parsed MQTT payload.
 */
std::vector<Metric> applyMapping(const nlohmann::json& doc, const std::vector<MqttMetricRule>& rules, unsigned long long timestamp);

#endif