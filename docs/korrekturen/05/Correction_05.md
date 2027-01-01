# Correction 05 – Handling Missing MQTT Fields

## Problem
If a DHT11 sensor payload contained a `temperature` field but no `humidity` field, the Gateway still generated a humidity metric with a value of `0.0`.

This could result in misleading industrial data being published through Sparkplug B and displayed on the Dashboard.

## Solution
In `gateway/src/MqttMapping.cpp`, `readOrDefault()` was replaced by a `buildMetric()` function returning `std::optional<Metric>`.

Missing fields are now skipped, while available fields continue to be mapped normally.

## Tests
- Added `testMissingMappedField()` in `gateway/tests/test_mqtt_mapping.cpp`.
- Verified that the available temperature metric is created and the missing humidity metric is omitted.
- Build successful; CTest passed (2/2).
- Integration testing confirmed that data publication continued without artificial default values.

## Result
Missing MQTT fields no longer generate misleading metrics.