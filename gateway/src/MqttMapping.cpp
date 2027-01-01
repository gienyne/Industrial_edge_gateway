#include "MqttMapping.h"
#include <cstdint>
#include <stdexcept>
#include <optional>


using json = nlohmann::json;

namespace
{
    std::optional<Metric> buildMetric(const json& node, const MqttMetricRule& rule, unsigned long long timestamp)
    {

        // Do not create a metric if the mapped JSON field is missing.
        if (!node.contains(rule.field)) {
            return std::nullopt;
        }

        Metric metric{rule.metricName, rule.dataType, false, rule.unit, timestamp};

        switch (rule.dataType){
            case MetricDataType::Boolean:
               metric.value = node.at(rule.field).get<bool>();
               break;

            case MetricDataType::Integer:
               metric.value = node.at(rule.field).get<int>();
               break;

            case MetricDataType::UInt32:
               metric.value = node.at(rule.field).get<std::uint32_t>();
               break;

            case MetricDataType::Double:
               metric.value = node.at(rule.field).get<double>();
               break;

            case MetricDataType::String:
               metric.value = node.at(rule.field).get<std::string>();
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

            if(auto metric = buildMetric(doc, rule, timestamp)){
                metrics.push_back(*metric);
            }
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

                    if (auto metric = buildMetric(element, rule, timestamp)){
                        metrics.push_back(*metric);
                    }
                }
            }
        }
    }

    return metrics;
}