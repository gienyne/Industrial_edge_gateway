#include "MqttMapping.h"
#include <cstdint>
#include <stdexcept>


using json = nlohmann::json;

namespace
{
    template <typename T>
    T readOrDefault(const json& node, const json::json_pointer& field)
    {
        return node.contains(field) ? node.at(field).get<T>() : T{};
    }

    Metric buildMetric(const json& node, const MqttMetricRule& rule, unsigned long long timestamp)
    {
        Metric metric{rule.metricName, rule.dataType, false, rule.unit, timestamp};

        switch (rule.dataType)
        {
            case MetricDataType::Boolean:
            metric.value = readOrDefault<bool>(node, rule.field);
            break;

            case MetricDataType::Integer:
            metric.value = readOrDefault<int>(node, rule.field);
            break;

            case MetricDataType::UInt32:
            metric.value = readOrDefault<std::uint32_t>(node, rule.field);
            break;

            case MetricDataType::Double:
            metric.value = readOrDefault<double>(node, rule.field);
            break;

            case MetricDataType::String:
            metric.value = readOrDefault<std::string>(node, rule.field);
            break;
        }

        return metric;

    }

    bool matches(const json& element, const std::map<std::string, std::string>& match)
    {
        if (!element.is_object()){
            throw std::runtime_error("Array element is not a JSON object");
        }

        for (const auto& [key, expected] : match){

            if (!element.contains(key) ||!element.at(key).is_string() || element.at(key).get<std::string>() != expected){
                return false;
            }
        }

        return true;

    }
}


std::vector<Metric> applyMapping(const json& doc, const std::vector<MqttMetricRule>& rules, unsigned long long timestamp)
{
    if (!doc.is_object()) {
        throw std::runtime_error("Payload is not a JSON object");
    }

    std::vector<Metric> metrics;

    for (const auto& rule : rules){

        if (rule.arrayPath.empty()){
            metrics.push_back(buildMetric(doc, rule, timestamp));
        }
        else{
            if (!doc.contains(rule.arrayPath)){
                continue;
            }

            const auto& array = doc.at(rule.arrayPath);

            if (!array.is_array()){
                continue;
            }

            for (const auto& element : array){
                if (matches(element, rule.match)){
                    metrics.push_back(buildMetric(element, rule, timestamp));
                }
            }
        }
    }

    return metrics;
}