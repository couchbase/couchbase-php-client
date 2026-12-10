/**
 * Copyright 2016-Present Couchbase, Inc.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "wrapper.hxx"

#include "conversion_utilities.hxx"

#include <core/utils/binary.hxx>
#include <core/utils/json.hxx>

#include <couchbase/best_effort_retry_strategy.hxx>
#include <couchbase/fail_fast_retry_strategy.hxx>
#include <couchbase/transactions/transaction_query_options.hxx>

#include <chrono>

namespace couchbase::php
{

std::vector<std::byte>
cb_binary_new(const zend_string* value)
{
  if (value == nullptr) {
    return {};
  }
  return core::utils::to_binary(ZSTR_VAL(value), ZSTR_LEN(value));
}

std::vector<std::byte>
cb_binary_new(const zval* value)
{
  if (value == nullptr || Z_TYPE_P(value) != IS_STRING) {
    return {};
  }
  return cb_binary_new(Z_STR_P(value));
}

std::string
cb_string_new(const zend_string* value)
{
  if (value == nullptr) {
    return {};
  }
  return { ZSTR_VAL(value), ZSTR_LEN(value) };
}

std::string
cb_string_new(const zval* value)
{
  if (value == nullptr || Z_TYPE_P(value) != IS_STRING) {
    return {};
  }
  return cb_string_new(Z_STR_P(value));
}

std::pair<core_error_info, std::optional<std::string>>
cb_get_string(const zval* options, std::string_view name)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), name.data(), name.size());
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("expected {} to be a string value in the options", name) },
               {} };
  }

  return { {}, cb_string_new(value) };
}

std::pair<core_error_info, std::optional<bool>>
cb_get_boolean(const zval* options, std::string_view name)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), name.data(), name.size());
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_TRUE:
      return { {}, true };
    case IS_FALSE:
      return { {}, false };
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("expected {} to be a boolean value in the options", name) },
               {} };
  }

  return {};
}

std::pair<core_error_info, std::optional<std::vector<std::byte>>>
cb_get_binary(const zval* options, std::string_view name)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), name.data(), name.size());
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("expected {} to be a string value in the options", name) },
               {} };
  }

  return { {}, cb_binary_new(value) };
}

std::pair<transactions::transaction_query_options, core_error_info>
zval_to_transactions_query_options(const zval* options)
{
  transactions::transaction_query_options query_options{};
  if (auto [e, scan_consistency] = cb_get_string(options, "scanConsistency"); scan_consistency) {
    if (scan_consistency == "notBounded") {
      query_options.scan_consistency(query_scan_consistency::not_bounded);
    } else if (scan_consistency == "requestPlus") {
      query_options.scan_consistency(query_scan_consistency::request_plus);
    } else if (scan_consistency) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("invalid value used for scan consistency: {}", *scan_consistency) } };
    }
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_integer<std::uint64_t>(options, "scanCap"); val) {
    query_options.scan_cap(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_integer<std::uint64_t>(options, "pipelineCap"); val) {
    query_options.pipeline_cap(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_integer<std::uint64_t>(options, "pipelineBatch"); val) {
    query_options.pipeline_batch(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_integer<std::uint64_t>(options, "maxParallelism"); val) {
    query_options.max_parallelism(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, profile] = cb_get_string(options, "profile"); profile) {
    if (profile == "off") {
      query_options.profile(query_profile::off);
    } else if (profile == "phases") {
      query_options.profile(query_profile::phases);
    } else if (profile == "timings") {
      query_options.profile(query_profile::timings);
    } else if (profile) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("invalid value used for profile: {}", *profile) } };
    }
  } else if (e.ec) {
    return { {}, e };
  }

  if (auto [e, val] = cb_get_boolean(options, "readonly"); val) {
    query_options.readonly(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_boolean(options, "flexIndex"); val) {
    query_options.readonly(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_boolean(options, "adHoc"); val) {
    query_options.readonly(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto [e, val] = cb_get_string(options, "clientContextId"); val) {
    query_options.client_context_id(val.value());
  } else if (e.ec) {
    return { {}, e };
  }
  if (const zval* value =
        zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("positionalParameters"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::vector<codec::binary> params{};
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
    {
      if (Z_TYPE_P(item) == IS_STRING) {
        params.emplace_back(cb_binary_new(item));
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   "expected encoded positional parameter to be a string" } };
      }
    }
    ZEND_HASH_FOREACH_END();

    query_options.encoded_positional_parameters(params);
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("namedParameters"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, codec::binary, std::less<>> params{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      if (Z_TYPE_P(item) == IS_STRING) {
        params[cb_string_new(key)] = cb_binary_new(item);
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("expected encoded named parameter to be a string: {}",
                               cb_string_new(key)) } };
      }
    }
    ZEND_HASH_FOREACH_END();

    query_options.encoded_named_parameters(std::move(params));
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("raw"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, codec::binary, std::less<>> params{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      if (Z_TYPE_P(item) == IS_STRING) {
        params[cb_string_new(key)] = cb_binary_new(item);
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("expected encoded raw parameter to be a string: {}",
                               cb_string_new(key)) } };
      }
    }
    ZEND_HASH_FOREACH_END();

    query_options.encoded_raw_options(std::move(params));
  }
  return { query_options, {} };
}

std::pair<core::operations::query_request, core_error_info>
zval_to_query_request(const zend_string* statement, const zval* options)
{
  core::operations::query_request request{ cb_string_new(statement) };
  if (auto e = cb_assign_timeout(request, options); e.ec) {
    return { {}, e };
  }
  if (auto [e, scan_consistency] = cb_get_string(options, "scanConsistency"); scan_consistency) {
    if (scan_consistency == "notBounded") {
      request.scan_consistency = query_scan_consistency::not_bounded;
    } else if (scan_consistency == "requestPlus") {
      request.scan_consistency = query_scan_consistency::request_plus;
    } else if (scan_consistency) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("invalid value used for scan consistency: {}", *scan_consistency) } };
    }
  } else if (e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.scan_cap, options, "scanCap"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.pipeline_cap, options, "pipelineCap"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.pipeline_batch, options, "pipelineBatch"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.max_parallelism, options, "maxParallelism"); e.ec) {
    return { {}, e };
  }
  if (auto [e, profile] = cb_get_string(options, "profile"); profile) {
    if (profile == "off") {
      request.profile = query_profile::off;
    } else if (profile == "phases") {
      request.profile = query_profile::phases;
    } else if (profile == "timings") {
      request.profile = query_profile::timings;
    } else if (profile) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("invalid value used for profile: {}", *profile) } };
    }
  } else if (e.ec) {
    return { {}, e };
  }

  if (auto e = cb_assign_boolean(request.readonly, options, "readonly"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.flex_index, options, "flexIndex"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.adhoc, options, "adHoc"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.use_replica, options, "useReplica"); e.ec) {
    return { {}, e };
  }
  if (const zval* value =
        zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("positionalParameters"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::vector<core::json_string> params{};
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
    {
      auto str = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
      params.emplace_back(std::move(str));
    }
    ZEND_HASH_FOREACH_END();

    request.positional_parameters = params;
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("namedParameters"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, couchbase::core::json_string, std::less<>> params{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      params[cb_string_new(key)] = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
    }
    ZEND_HASH_FOREACH_END();

    request.named_parameters = params;
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("raw"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, couchbase::core::json_string, std::less<>> params{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      params[cb_string_new(key)] = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
    }
    ZEND_HASH_FOREACH_END();

    request.raw = params;
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("consistentWith"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::vector<mutation_token> vectors{};
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
    {
      std::uint64_t partition_uuid{ 0 };
      std::uint64_t sequence_number{ 0 };
      std::uint16_t partition_id{ 0 };
      std::string bucket_name{};
      if (auto e = cb_assign_integer(partition_id, item, "partitionId"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_integer(partition_uuid, item, "partitionUuid"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_integer(sequence_number, item, "sequenceNumber"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_string(bucket_name, item, "bucketName"); e.ec) {
        return { {}, e };
      }
      vectors.emplace_back(partition_uuid, sequence_number, partition_id, bucket_name);
    }
    ZEND_HASH_FOREACH_END();

    request.mutation_state = vectors;
  }
  if (auto e = cb_assign_string(request.client_context_id, options, "clientContextId"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.metrics, options, "metrics"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.preserve_expiry, options, "preserveExpiry"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(request.query_context, options, "queryContext"); e.ec) {
    return { {}, e };
  }
  return { request, {} };
}

void
query_response_to_zval(zval* return_value, const core::operations::query_response& resp)
{
  array_init(return_value);
  add_assoc_string(return_value, "servedByNode", resp.served_by_node.c_str());

  zval rows;
  array_init(&rows);
  for (const auto& row : resp.rows) {
    add_next_index_string(&rows, row.c_str());
  }
  add_assoc_zval(return_value, "rows", &rows);

  zval meta;
  array_init(&meta);
  add_assoc_string(&meta, "clientContextId", resp.meta.client_context_id.c_str());
  add_assoc_string(&meta, "requestId", resp.meta.request_id.c_str());
  add_assoc_string(&meta, "status", resp.meta.status.c_str());
  if (resp.meta.profile.has_value()) {
    add_assoc_string(&meta, "profile", resp.meta.profile.value().c_str());
  }
  if (resp.meta.signature.has_value()) {
    add_assoc_string(&meta, "signature", resp.meta.signature.value().c_str());
  }
  if (resp.meta.metrics.has_value()) {
    zval metrics;
    array_init(&metrics);
    add_assoc_long(&metrics, "errorCount", resp.meta.metrics.value().error_count);
    add_assoc_long(&metrics, "mutationCount", resp.meta.metrics.value().mutation_count);
    add_assoc_long(&metrics, "resultCount", resp.meta.metrics.value().result_count);
    add_assoc_long(&metrics, "resultSize", resp.meta.metrics.value().result_size);
    add_assoc_long(&metrics, "sortCount", resp.meta.metrics.value().sort_count);
    add_assoc_long(&metrics, "warningCount", resp.meta.metrics.value().warning_count);
    add_assoc_long(
      &metrics,
      "elapsedTime",
      std::chrono::duration_cast<std::chrono::milliseconds>(resp.meta.metrics.value().elapsed_time)
        .count());
    add_assoc_long(&metrics,
                   "executionTime",
                   std::chrono::duration_cast<std::chrono::milliseconds>(
                     resp.meta.metrics.value().execution_time)
                     .count());

    add_assoc_zval(&meta, "metrics", &metrics);
  }
  if (resp.meta.errors.has_value()) {
    zval errors;
    array_init(&errors);
    for (const auto& e : resp.meta.errors.value()) {
      zval error;
      array_init(&error);

      add_assoc_long(&error, "code", e.code);
      add_assoc_string(&error, "code", e.message.c_str());
      if (e.reason.has_value()) {
        add_assoc_long(&error, "reason", e.reason.value());
      }
      if (e.retry.has_value()) {
        add_assoc_bool(&error, "retry", e.retry.value());
      }

      add_next_index_zval(&errors, &error);
    }
    add_assoc_zval(return_value, "errors", &errors);
  }
  if (resp.meta.warnings.has_value()) {
    zval warnings;
    array_init(&warnings);
    for (const auto& w : resp.meta.warnings.value()) {
      zval warning;
      array_init(&warning);

      add_assoc_long(&warning, "code", w.code);
      add_assoc_string(&warning, "code", w.message.c_str());
      if (w.reason.has_value()) {
        add_assoc_long(&warning, "reason", w.reason.value());
      }
      if (w.retry.has_value()) {
        add_assoc_bool(&warning, "retry", w.retry.value());
      }

      add_next_index_zval(&warnings, &warning);
    }
    add_assoc_zval(return_value, "warnings", &warnings);
  }

  add_assoc_zval(return_value, "meta", &meta);
}

void
search_query_response_to_zval(zval* return_value, const core::operations::search_response& resp)
{
  array_init(return_value);

  add_assoc_string(return_value, "status", resp.status.c_str());
  add_assoc_string(return_value, "error", resp.error.c_str());

  zval rows;
  array_init(&rows);
  for (const auto& row : resp.rows) {
    zval z_row;
    array_init(&z_row);
    add_assoc_string(&z_row, "index", row.index.c_str());
    add_assoc_string(&z_row, "id", row.id.c_str());
    add_assoc_string(&z_row, "fields", row.fields.c_str());
    add_assoc_string(&z_row, "explanation", row.explanation.c_str());
    add_assoc_double(&z_row, "score", row.score);

    zval z_locations;
    array_init(&z_locations);
    for (const auto& location : row.locations) {
      zval z_location;
      array_init(&z_location);
      add_assoc_string(&z_location, "field", location.field.c_str());
      add_assoc_string(&z_location, "term", location.term.c_str());
      add_assoc_long(&z_location, "position", location.position);
      add_assoc_long(&z_location, "startOffset", location.start_offset);
      add_assoc_long(&z_location, "endOffset", location.end_offset);

      if (location.array_positions.has_value()) {
        zval z_array_positions;
        array_init(&z_array_positions);
        for (const auto& position : location.array_positions.value()) {
          add_next_index_long(&z_array_positions, static_cast<zend_long>(position));
        }

        add_assoc_zval(&z_location, "arrayPositions", &z_array_positions);
      }
      add_next_index_zval(&z_locations, &z_location);
    }
    add_assoc_zval(&z_row, "locations", &z_locations);

    zval fragments;
    array_init(&fragments);
    for (const auto& [field, fragment] : row.fragments) {
      zval z_fragment_values;
      array_init(&z_fragment_values);

      for (const auto& fragment_value : fragment) {
        add_next_index_string(&z_fragment_values, fragment_value.c_str());
      }

      add_assoc_zval(&fragments, field.c_str(), &z_fragment_values);
    }
    add_assoc_zval(&z_row, "fragments", &fragments);

    add_next_index_zval(&rows, &z_row);
  }
  add_assoc_zval(return_value, "rows", &rows);

  zval metadata;
  array_init(&metadata);
  add_assoc_string(&metadata, "clientContextId", resp.meta.client_context_id.c_str());

  zval metrics;
  array_init(&metrics);
  add_assoc_long(&metrics, "tookNanoseconds", resp.meta.metrics.took.count());
  add_assoc_long(&metrics, "totalRows", resp.meta.metrics.total_rows);
  add_assoc_double(&metrics, "maxScore", resp.meta.metrics.max_score);
  add_assoc_long(&metrics, "successPartitionCount", resp.meta.metrics.success_partition_count);
  add_assoc_long(&metrics, "errorPartitionCount", resp.meta.metrics.error_partition_count);
  add_assoc_zval(&metadata, "metrics", &metrics);

  zval errors;
  array_init(&errors);
  for (const auto& [location, message] : resp.meta.errors) {
    add_assoc_string(&errors, location.c_str(), message.c_str());
  }
  add_assoc_zval(&metadata, "errors", &errors);

  add_assoc_zval(return_value, "meta", &metadata);

  zval facets;
  array_init(&facets);
  for (const auto& facet : resp.facets) {
    zval z_facet;
    array_init(&z_facet);
    add_assoc_string(&z_facet, "name", facet.name.c_str());
    add_assoc_string(&z_facet, "field", facet.field.c_str());
    add_assoc_long(&z_facet, "total", facet.total);
    add_assoc_long(&z_facet, "missing", facet.missing);
    add_assoc_long(&z_facet, "other", facet.other);

    zval terms;
    array_init(&terms);
    for (const auto& term : facet.terms) {
      zval z_term;
      array_init(&z_term);
      add_assoc_string(&z_term, "term", term.term.c_str());
      add_assoc_long(&z_term, "count", term.count);
      add_next_index_zval(&terms, &z_term);
    }
    add_assoc_zval(&z_facet, "terms", &terms);

    zval date_ranges;
    array_init(&date_ranges);
    for (const auto& range : facet.date_ranges) {
      zval z_range;
      array_init(&z_range);
      add_assoc_string(&z_range, "name", range.name.c_str());
      add_assoc_long(&z_range, "count", range.count);
      if (range.start.has_value()) {
        add_assoc_string(&z_range, "start", range.start.value().c_str());
      }
      if (range.end.has_value()) {
        add_assoc_string(&z_range, "end", range.end.value().c_str());
      }
      add_next_index_zval(&date_ranges, &z_range);
    }
    add_assoc_zval(&z_facet, "dateRanges", &date_ranges);

    zval numeric_ranges;
    array_init(&numeric_ranges);
    for (const auto& range : facet.numeric_ranges) {
      zval z_range;
      array_init(&z_range);
      add_assoc_string(&z_range, "name", range.name.c_str());
      add_assoc_long(&z_range, "count", range.count);
      if (std::holds_alternative<std::uint64_t>(range.min)) {
        add_assoc_long(&z_range, "min", std::get<std::uint64_t>(range.min));
      } else if (std::holds_alternative<double>(range.min)) {
        add_assoc_double(&z_range, "min", std::get<double>(range.min));
      }
      if (std::holds_alternative<std::uint64_t>(range.max)) {
        add_assoc_long(&z_range, "max", std::get<std::uint64_t>(range.max));
      } else if (std::holds_alternative<double>(range.max)) {
        add_assoc_double(&z_range, "max", std::get<double>(range.max));
      }
      add_next_index_zval(&numeric_ranges, &z_range);
    }
    add_assoc_zval(&z_facet, "numericRanges", &numeric_ranges);

    add_next_index_zval(&facets, &z_facet);
  }
  add_assoc_zval(return_value, "facets", &facets);
}

std::pair<core::operations::search_request, core_error_info>
zval_to_common_search_request(const zend_string* index_name,
                              const zend_string* query,
                              const zval* options)
{
  couchbase::core::operations::search_request request{ cb_string_new(index_name),
                                                       cb_string_new(query) };
  if (auto e = cb_assign_timeout(request, options); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(request.bucket_name, options, "bucketName"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(request.scope_name, options, "scopeName"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.limit, options, "limit"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_integer(request.skip, options, "skip"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.explain, options, "explain"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.disable_scoring, options, "disableScoring"); e.ec) {
    return { {}, e };
  }
  if (const zval* scoring = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("scoring"));
      scoring != nullptr && Z_TYPE_P(scoring) == IS_ARRAY) {
    if (auto [e, strategy] = cb_get_string(scoring, "strategy"); strategy) {
      if (strategy == "none") {
        request.scoring = core::search_scoring_none{};
      } else if (strategy == "rrf") {
        core::search_scoring_reciprocal_rank_fusion rrf{};
        if (auto [e, val] = cb_get_integer<std::uint32_t>(scoring, "rankConstant"); val) {
          rrf.rank_constant = val.value();
        } else if (e.ec) {
          return { {}, e };
        }
        if (auto [e, val] = cb_get_integer<std::uint32_t>(scoring, "windowSize"); val) {
          rrf.window_size = val.value();
        } else if (e.ec) {
          return { {}, e };
        }
        request.scoring = rrf;
      } else if (strategy == "rsf") {
        core::search_scoring_relative_score_fusion rsf{};
        if (auto [e, val] = cb_get_integer<std::uint32_t>(scoring, "windowSize"); val) {
          rsf.window_size = val.value();
        } else if (e.ec) {
          return { {}, e };
        }
        request.scoring = rsf;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid value used for scoring strategy: {}", *strategy) } };
      }
    } else if (e.ec) {
      return { {}, e };
    }
  }
  if (auto e = cb_assign_boolean(request.include_locations, options, "includeLocations"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(request.show_request, options, "showRequest"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_vector_of_strings(request.highlight_fields, options, "highlightFields");
      e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_vector_of_strings(request.fields, options, "fields"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_vector_of_strings(request.collections, options, "collections"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_vector_of_strings(request.sort_specs, options, "sortSpecs"); e.ec) {
    return { {}, e };
  }

  if (auto [e, highlight_style] = cb_get_string(options, "highlightStyle"); highlight_style) {
    if (highlight_style == "html" || highlight_style == "simple") {
      request.highlight_style = core::search_highlight_style::html;
    } else if (highlight_style == "ansi") {
      request.highlight_style = core::search_highlight_style::ansi;
    } else if (highlight_style) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 fmt::format("invalid value used for highlight style: {}", *highlight_style) } };
    }
  } else if (e.ec) {
    return { {}, e };
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("consistentWith"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::vector<mutation_token> vectors{};
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
    {
      std::uint64_t partition_uuid;
      std::uint64_t sequence_number;
      std::uint16_t partition_id;
      std::string bucket_name;
      if (auto e = cb_assign_integer(partition_id, item, "partitionId"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_integer(partition_uuid, item, "partitionUuid"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_integer(sequence_number, item, "sequenceNumber"); e.ec) {
        return { {}, e };
      }
      if (auto e = cb_assign_string(bucket_name, item, "bucketName"); e.ec) {
        return { {}, e };
      }
      vectors.emplace_back(
        mutation_token{ partition_uuid, sequence_number, partition_id, bucket_name });
    }
    ZEND_HASH_FOREACH_END();

    request.mutation_state = vectors;
  }

  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("raw"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, core::json_string> params{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      params[cb_string_new(key)] = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
    }
    ZEND_HASH_FOREACH_END();

    request.raw = params;
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("facets"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    std::map<std::string, std::string> facets{};
    const zend_string* key = nullptr;
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(value), key, item)
    {
      facets[cb_string_new(key)] = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
    }
    ZEND_HASH_FOREACH_END();

    request.facets = facets;
  }
  if (auto e = cb_assign_string(request.client_context_id, options, "clientContextId"); e.ec) {
    return { {}, e };
  }
  return { request, {} };
}

core_error_info
cb_fill_analytics_link(core::management::analytics::couchbase_remote_link& dst, const zval* src)
{
  if (auto e = cb_assign_string(dst.link_name, src, "linkName"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.dataverse, src, "dataverse"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.hostname, src, "hostname"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.username, src, "username"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.password, src, "password"); e.ec) {
    return e;
  }

  auto [err, encryption_level] = cb_get_string(src, "encryptionLevel");
  if (err.ec) {
    return err;
  }

  if (!encryption_level.has_value()) {
    dst.encryption.level = core::management::analytics::couchbase_link_encryption_level::none;
  } else if (encryption_level.value() == "none") {
    dst.encryption.level = core::management::analytics::couchbase_link_encryption_level::none;
  } else if (encryption_level.value() == "half") {
    dst.encryption.level = core::management::analytics::couchbase_link_encryption_level::half;
  } else if (encryption_level.value() == "full") {
    dst.encryption.level = core::management::analytics::couchbase_link_encryption_level::full;
  } else {
    return { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("invalid value used for encryptionLevel: {}", *encryption_level) };
  }

  if (auto e = cb_assign_string(dst.encryption.certificate, src, "certificate"); e.ec) {
    return e;
  }
  if (auto e = cb_assign_string(dst.encryption.client_certificate, src, "clientCertificate");
      e.ec) {
    return e;
  }
  if (auto e = cb_assign_string(dst.encryption.client_key, src, "clientKey"); e.ec) {
    return e;
  }

  return {};
}

core_error_info
cb_fill_analytics_link(core::management::analytics::azure_blob_external_link& dst, const zval* src)
{
  if (auto e = cb_assign_string(dst.link_name, src, "linkName"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.dataverse, src, "dataverse"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.connection_string, src, "connectionString"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.account_name, src, "accountName"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.account_key, src, "accountKey"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.shared_access_signature, src, "sharedAccessSignature"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.blob_endpoint, src, "blobEndpoint"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.endpoint_suffix, src, "endpointSuffix"); e.ec) {
    return e;
  }

  return {};
}

core_error_info
cb_fill_analytics_link(core::management::analytics::s3_external_link& dst, const zval* src)
{
  if (auto e = cb_assign_string(dst.link_name, src, "linkName"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.dataverse, src, "dataverse"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.access_key_id, src, "accessKeyId"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.secret_access_key, src, "secretAccessKey"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.session_token, src, "sessionToken"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.region, src, "region"); e.ec) {
    return e;
  }

  if (auto e = cb_assign_string(dst.service_endpoint, src, "serviceEndpoint"); e.ec) {
    return e;
  }

  return {};
}

core_error_info
cb_string_to_cas(const std::string& cas_string, couchbase::cas& cas)
{
  try {
    std::size_t end = 0;
    const std::uint64_t cas_value = std::stoull(cas_string, &end, 16);
    if (end != cas_string.size()) {
      return { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("trailing characters are not allowed in CAS value: \"{}\"",
                           cas_string) };
    }
    cas = couchbase::cas{ cas_value };
  } catch (const std::invalid_argument&) {
    return { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("no numeric conversion could be performed for encoded CAS value: \"{}\"",
                         cas_string) };
  } catch (const std::out_of_range&) {
    return { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("the number encoded as CAS is out of the range of representable values by "
                         "a unsigned long long: \"{}\"",
                         cas_string) };
  }
  return {};
}

std::pair<core_error_info, std::optional<couchbase::cas>>
cb_get_cas(const zval* options)
{
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("cas"));
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING: {
      couchbase::cas cas;
      if (auto e = cb_string_to_cas(std::string(Z_STRVAL_P(value), Z_STRLEN_P(value)), cas); e.ec) {
        return { e, {} };
      }
      return { {}, cas };
    }
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected CAS to be a string in the options" },
               {} };
  }
  return {};
}

core_error_info
cb_assign_cas(couchbase::cas& cas, const zval* document)
{
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(document), ZEND_STRL("cas"));
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING:
      break;
    default:
      return { errc::common::invalid_argument,
               ERROR_LOCATION,
               "expected CAS to be a string in the options" };
  }
  cb_string_to_cas(std::string(Z_STRVAL_P(value), Z_STRLEN_P(value)), cas);
  return {};
}

core_error_info
cb_assign_vector_of_strings(std::vector<std::string>& field,
                            const zval* options,
                            std::string_view name)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options" };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), name.data(), name.size());
  if (value == nullptr || Z_TYPE_P(value) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(value) != IS_ARRAY) {
    return { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("expected array for options argument \"{}\"", name) };
  }

  zval* item;
  ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
  {
    if (Z_TYPE_P(item) != IS_STRING) {
      return { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format(
                 "expected \"{}\" option to be an array of strings, detected non-string value",
                 name) };
    }
    auto str = std::string({ Z_STRVAL_P(item), Z_STRLEN_P(item) });
    field.emplace_back(cb_string_new(item));
  }
  ZEND_HASH_FOREACH_END();
  return {};
}

std::pair<core_error_info, std::optional<std::chrono::milliseconds>>
cb_get_timeout(const zval* options)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("timeoutMilliseconds"));
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_LONG:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected timeoutMilliseconds to be a number in the options" },
               {} };
  }
  return { {}, std::chrono::milliseconds(Z_LVAL_P(value)) };
}

std::pair<core_error_info, std::optional<couchbase::durability_level>>
cb_get_durability_level(const zval* options)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("durabilityLevel"));
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected durabilityLevel to be a string in the options" },
               {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("none")) == 0) {
    return { {}, couchbase::durability_level::none };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("majority")) == 0) {
    return { {}, couchbase::durability_level::majority };
  }
  if (zend_binary_strcmp(
        Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("majorityAndPersistToActive")) == 0) {
    return { {}, couchbase::durability_level::majority_and_persist_to_active };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("persistToMajority")) ==
      0) {
    return { {}, couchbase::durability_level::persist_to_majority };
  }
  return { { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unknown durabilityLevel: {}",
                         std::string_view(Z_STRVAL_P(value), Z_STRLEN_P(value))) },
           {} };
}

std::pair<core_error_info, std::shared_ptr<couchbase::retry_strategy>>
cb_get_retry_strategy(const zval* options)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("retryStrategy"));
  if (value == nullptr) {
    return {};
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return {};
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected retryStrategy to be a string in the options" },
               {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("bestEffort")) == 0) {
    return { {}, couchbase::make_best_effort_retry_strategy() };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("failFast")) == 0) {
    return { {}, couchbase::make_fail_fast_retry_strategy() };
  }
  return { { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unknown retryStrategy: {}",
                         std::string_view(Z_STRVAL_P(value), Z_STRLEN_P(value))) },
           {} };
}

std::pair<core_error_info, std::optional<couchbase::persist_to>>
cb_get_legacy_durability_persist_to(const zval* options)
{
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("persistTo"));
  if (value == nullptr) {
    return { {}, couchbase::persist_to::none };
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return { {}, couchbase::persist_to::none };
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected persistTo to be a string in the options" },
               {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("none")) == 0) {
    return { {}, couchbase::persist_to::none };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("active")) == 0) {
    return { {}, couchbase::persist_to::active };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("one")) == 0) {
    return { {}, couchbase::persist_to::one };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("two")) == 0) {
    return { {}, couchbase::persist_to::two };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("three")) == 0) {
    return { {}, couchbase::persist_to::three };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("four")) == 0) {
    return { {}, couchbase::persist_to::four };
  }
  return { { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unknown persistTo: {}",
                         std::string_view(Z_STRVAL_P(value), Z_STRLEN_P(value))) },
           {} };
}

std::pair<core_error_info, std::optional<couchbase::replicate_to>>
cb_get_legacy_durability_replicate_to(const zval* options)
{
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("replicateTo"));
  if (value == nullptr) {
    return { {}, couchbase::replicate_to::none };
  }
  switch (Z_TYPE_P(value)) {
    case IS_NULL:
      return { {}, couchbase::replicate_to::none };
    case IS_STRING:
      break;
    default:
      return { { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "expected replicateTo to be a string in the options" },
               {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("none")) == 0) {
    return { {}, couchbase::replicate_to::none };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("one")) == 0) {
    return { {}, couchbase::replicate_to::one };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("two")) == 0) {
    return { {}, couchbase::replicate_to::two };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("three")) == 0) {
    return { {}, couchbase::replicate_to::three };
  }
  return { { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unknown replicateTo: {}",
                         std::string_view(Z_STRVAL_P(value), Z_STRLEN_P(value))) },
           {} };
}

auto
cb_needs_request_with_legacy_durability(
  const std::optional<std::pair<couchbase::persist_to, couchbase::replicate_to>>& constraints)
  -> bool
{
  if (!constraints.has_value()) {
    return false;
  }
  auto [persist_to, replicate_to] = constraints.value();
  return persist_to != couchbase::persist_to::none || replicate_to != couchbase::replicate_to::none;
}

std::pair<core_error_info, std::optional<std::pair<couchbase::persist_to, couchbase::replicate_to>>>
cb_get_legacy_durability_constraints(const zval* options)
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return {
      { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options argument" }, {}
    };
  }

  auto [e1, persist_to] = cb_get_legacy_durability_persist_to(options);
  if (e1.ec) {
    return { e1, {} };
  }
  auto [e2, replicate_to] = cb_get_legacy_durability_replicate_to(options);
  if (e2.ec) {
    return { e2, {} };
  }
  return { {},
           std::make_pair(persist_to.value_or(couchbase::persist_to::none),
                          replicate_to.value_or(couchbase::replicate_to::none)) };
}

auto
decode_lookup_subdoc_opcode(const zval* spec)
  -> std::pair<core::protocol::subdoc_opcode, core_error_info>
{
  if (spec == nullptr || Z_TYPE_P(spec) != IS_ARRAY) {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               "expected that spec will be represented as an array" } };
  }
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(spec), ZEND_STRL("opcode"));
  if (value == nullptr || Z_TYPE_P(value) != IS_STRING) {
    return {
      {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing opcode field of the spec" }
    };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("getDocument")) == 0) {
    return { { core::protocol::subdoc_opcode::get_doc }, {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("get")) == 0) {
    return { { core::protocol::subdoc_opcode::get }, {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("exists")) == 0) {
    return { { core::protocol::subdoc_opcode::exists }, {} };
  }
  if (zend_binary_strcmp(Z_STRVAL_P(value), Z_STRLEN_P(value), ZEND_STRL("getCount")) == 0) {
    return { { core::protocol::subdoc_opcode::get_count }, {} };
  }
  return { {},
           { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unexpected opcode field of the spec: \"{}\"",
                         std::string(Z_STRVAL_P(value), Z_STRLEN_P(value))) } };
}

namespace
{
auto
zval_to_eventing_keyspace(const zval* value, std::string_view field_name)
  -> std::pair<core::management::eventing::function_keyspace, core_error_info>
{
  if (value == nullptr || Z_TYPE_P(value) != IS_ARRAY) {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("expected array for {}", field_name) } };
  }
  core::management::eventing::function_keyspace keyspace{};
  if (auto [e, bucket] = cb_get_string(value, "bucket"); e.ec) {
    return { {}, e };
  } else if (bucket && !bucket->empty()) {
    keyspace.bucket = std::move(*bucket);
  } else {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("missing bucket name in {}", field_name) } };
  }
  if (auto e = cb_assign_string(keyspace.scope, value, "scope"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(keyspace.collection, value, "collection"); e.ec) {
    return { {}, e };
  }
  return { std::move(keyspace), {} };
}

void
eventing_keyspace_to_zval(zval* return_value,
                          const core::management::eventing::function_keyspace& keyspace)
{
  array_init(return_value);
  add_assoc_stringl(return_value, "bucket", keyspace.bucket.data(), keyspace.bucket.size());
  if (keyspace.scope) {
    add_assoc_stringl(return_value, "scope", keyspace.scope->data(), keyspace.scope->size());
  }
  if (keyspace.collection) {
    add_assoc_stringl(
      return_value, "collection", keyspace.collection->data(), keyspace.collection->size());
  }
}

auto
is_masked_secret(const std::string& value) -> bool
{
  return value.empty() || value == "*****";
}
} // namespace

auto
zval_to_eventing_function(const zval* function)
  -> std::pair<core::management::eventing::function, core_error_info>
{
  if (function == nullptr || Z_TYPE_P(function) != IS_ARRAY) {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               "expected array for eventing function argument" } };
  }

  core::management::eventing::function result{};
  if (auto [e, name] = cb_get_string(function, "name"); e.ec) {
    return { {}, e };
  } else if (name && !name->empty()) {
    result.name = std::move(*name);
  } else {
    return {
      {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing name in eventing function" }
    };
  }

  if (auto [e, code] = cb_get_string(function, "code"); e.ec) {
    return { {}, e };
  } else if (code) {
    result.code = std::move(*code);
  } else {
    return {
      {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing code in eventing function" }
    };
  }

  if (const zval* val = zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("metadataKeyspace"));
      val != nullptr) {
    auto [ks, e] = zval_to_eventing_keyspace(val, "metadataKeyspace");
    if (e.ec) {
      return { {}, e };
    }
    result.metadata_keyspace = std::move(ks);
  } else {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               "missing metadataKeyspace in eventing function" } };
  }

  if (const zval* val = zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("sourceKeyspace"));
      val != nullptr) {
    auto [ks, e] = zval_to_eventing_keyspace(val, "sourceKeyspace");
    if (e.ec) {
      return { {}, e };
    }
    result.source_keyspace = std::move(ks);
  } else {
    return { {},
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               "missing sourceKeyspace in eventing function" } };
  }

  if (auto e = cb_assign_string(result.version, function, "version"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(result.enforce_schema, function, "enforceSchema"); e.ec) {
    return { {}, e };
  }
  if (auto [e, uuid] = cb_get_integer<std::int64_t>(function, "handlerUuid"); e.ec) {
    return { {}, e };
  } else if (uuid) {
    result.handler_uuid = uuid;
  }
  if (auto e = cb_assign_string(result.function_instance_id, function, "functionInstanceId");
      e.ec) {
    return { {}, e };
  }

  if (const zval* buckets =
        zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("bucketBindings"));
      buckets != nullptr && Z_TYPE_P(buckets) != IS_NULL) {
    if (Z_TYPE_P(buckets) != IS_ARRAY) {
      return {
        {}, { errc::common::invalid_argument, ERROR_LOCATION, "expected array for bucketBindings" }
      };
    }
    const zval* item = nullptr;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(buckets), item)
    {
      if (Z_TYPE_P(item) != IS_ARRAY) {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   "expected array for bucket binding entry" } };
      }
      core::management::eventing::function_bucket_binding binding{};
      if (auto [e, alias] = cb_get_string(item, "alias"); e.ec) {
        return { {}, e };
      } else if (alias && !alias->empty()) {
        binding.alias = std::move(*alias);
      } else {
        return {
          {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing alias in bucket binding" }
        };
      }
      const zval* ks_val = zend_symtable_str_find(Z_ARRVAL_P(item), ZEND_STRL("keyspace"));
      auto [ks, ks_err] = zval_to_eventing_keyspace(ks_val, "bucketBindings[].keyspace");
      if (ks_err.ec) {
        return { {}, ks_err };
      }
      binding.name = std::move(ks);
      if (auto [e, access] = cb_get_string(item, "access"); e.ec) {
        return { {}, e };
      } else if (access) {
        if (*access == "readOnly" || *access == "r") {
          binding.access = core::management::eventing::function_bucket_access::read_only;
        } else if (*access == "readWrite" || *access == "rw") {
          binding.access = core::management::eventing::function_bucket_access::read_write;
        } else {
          return { {},
                   { errc::common::invalid_argument,
                     ERROR_LOCATION,
                     fmt::format("invalid bucket binding access: {}", *access) } };
        }
      }
      result.bucket_bindings.emplace_back(std::move(binding));
    }
    ZEND_HASH_FOREACH_END();
  }

  if (const zval* urls = zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("urlBindings"));
      urls != nullptr && Z_TYPE_P(urls) != IS_NULL) {
    if (Z_TYPE_P(urls) != IS_ARRAY) {
      return {
        {}, { errc::common::invalid_argument, ERROR_LOCATION, "expected array for urlBindings" }
      };
    }
    const zval* item = nullptr;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(urls), item)
    {
      if (Z_TYPE_P(item) != IS_ARRAY) {
        return {
          {},
          { errc::common::invalid_argument, ERROR_LOCATION, "expected array for url binding entry" }
        };
      }
      core::management::eventing::function_url_binding binding{};
      if (auto [e, alias] = cb_get_string(item, "alias"); e.ec) {
        return { {}, e };
      } else if (alias && !alias->empty()) {
        binding.alias = std::move(*alias);
      } else {
        return {
          {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing alias in url binding" }
        };
      }
      if (auto [e, hostname] = cb_get_string(item, "hostname"); e.ec) {
        return { {}, e };
      } else if (hostname && !hostname->empty()) {
        binding.hostname = std::move(*hostname);
      } else {
        return {
          {}, { errc::common::invalid_argument, ERROR_LOCATION, "missing hostname in url binding" }
        };
      }
      if (auto e = cb_assign_boolean(binding.allow_cookies, item, "allowCookies"); e.ec) {
        return { {}, e };
      }
      if (auto e =
            cb_assign_boolean(binding.validate_ssl_certificate, item, "validateSslCertificate");
          e.ec) {
        return { {}, e };
      }
      if (const zval* auth = zend_symtable_str_find(Z_ARRVAL_P(item), ZEND_STRL("auth"));
          auth != nullptr && Z_TYPE_P(auth) != IS_NULL) {
        if (Z_TYPE_P(auth) != IS_ARRAY) {
          return { {},
                   { errc::common::invalid_argument,
                     ERROR_LOCATION,
                     "expected array for url binding auth" } };
        }
        auto [e, auth_type] = cb_get_string(auth, "authType");
        if (e.ec) {
          return { {}, e };
        }
        if (!auth_type || *auth_type == "no-auth") {
          binding.auth = core::management::eventing::function_url_no_auth{};
        } else if (*auth_type == "basic") {
          core::management::eventing::function_url_auth_basic basic{};
          if (auto e2 = cb_assign_string(basic.username, auth, "username"); e2.ec) {
            return { {}, e2 };
          }
          if (auto e2 = cb_assign_string(basic.password, auth, "password"); e2.ec) {
            return { {}, e2 };
          }
          binding.auth = std::move(basic);
        } else if (*auth_type == "digest") {
          core::management::eventing::function_url_auth_digest digest{};
          if (auto e2 = cb_assign_string(digest.username, auth, "username"); e2.ec) {
            return { {}, e2 };
          }
          if (auto e2 = cb_assign_string(digest.password, auth, "password"); e2.ec) {
            return { {}, e2 };
          }
          binding.auth = std::move(digest);
        } else if (*auth_type == "bearer") {
          core::management::eventing::function_url_auth_bearer bearer{};
          if (auto e2 = cb_assign_string(bearer.key, auth, "bearerKey"); e2.ec) {
            return { {}, e2 };
          }
          binding.auth = std::move(bearer);
        } else {
          return { {},
                   { errc::common::invalid_argument,
                     ERROR_LOCATION,
                     fmt::format("invalid url binding authType: {}", *auth_type) } };
        }
      }
      result.url_bindings.emplace_back(std::move(binding));
    }
    ZEND_HASH_FOREACH_END();
  }

  if (const zval* constants =
        zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("constantBindings"));
      constants != nullptr && Z_TYPE_P(constants) != IS_NULL) {
    if (Z_TYPE_P(constants) != IS_ARRAY) {
      return {
        {},
        { errc::common::invalid_argument, ERROR_LOCATION, "expected array for constantBindings" }
      };
    }
    const zval* item = nullptr;
    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(constants), item)
    {
      if (Z_TYPE_P(item) != IS_ARRAY) {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   "expected array for constant binding entry" } };
      }
      core::management::eventing::function_constant_binding binding{};
      if (auto [e, alias] = cb_get_string(item, "alias"); e.ec) {
        return { {}, e };
      } else if (alias && !alias->empty()) {
        binding.alias = std::move(*alias);
      } else {
        return {
          {},
          { errc::common::invalid_argument, ERROR_LOCATION, "missing alias in constant binding" }
        };
      }
      if (auto [e, literal] = cb_get_string(item, "literal"); e.ec) {
        return { {}, e };
      } else if (literal) {
        binding.literal = std::move(*literal);
      } else {
        return {
          {},
          { errc::common::invalid_argument, ERROR_LOCATION, "missing literal in constant binding" }
        };
      }
      result.constant_bindings.emplace_back(std::move(binding));
    }
    ZEND_HASH_FOREACH_END();
  }

  if (const zval* settings = zend_symtable_str_find(Z_ARRVAL_P(function), ZEND_STRL("settings"));
      settings != nullptr && Z_TYPE_P(settings) != IS_NULL) {
    if (Z_TYPE_P(settings) != IS_ARRAY) {
      return { {},
               { errc::common::invalid_argument, ERROR_LOCATION, "expected array for settings" } };
    }
    auto& dst = result.settings;

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "cppWorkerThreadCount"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.cpp_worker_count = v;
    }

    if (auto [e, v] = cb_get_string(settings, "dcpStreamBoundary"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "everything") {
        dst.dcp_stream_boundary = core::management::eventing::function_dcp_boundary::everything;
      } else if (*v == "from_now") {
        dst.dcp_stream_boundary = core::management::eventing::function_dcp_boundary::from_now;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid dcpStreamBoundary: {}", *v) } };
      }
    }

    if (auto e = cb_assign_string(dst.description, settings, "description"); e.ec) {
      return { {}, e };
    }

    if (auto [e, v] = cb_get_string(settings, "deploymentStatus"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "deployed") {
        dst.deployment_status = core::management::eventing::function_deployment_status::deployed;
      } else if (*v == "undeployed") {
        dst.deployment_status = core::management::eventing::function_deployment_status::undeployed;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid deploymentStatus: {}", *v) } };
      }
    }

    if (auto [e, v] = cb_get_string(settings, "processingStatus"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "running") {
        dst.processing_status = core::management::eventing::function_processing_status::running;
      } else if (*v == "paused") {
        dst.processing_status = core::management::eventing::function_processing_status::paused;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid processingStatus: {}", *v) } };
      }
    }

    if (auto [e, v] = cb_get_string(settings, "logLevel"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "INFO") {
        dst.log_level = core::management::eventing::function_log_level::info;
      } else if (*v == "ERROR") {
        dst.log_level = core::management::eventing::function_log_level::error;
      } else if (*v == "WARNING") {
        dst.log_level = core::management::eventing::function_log_level::warning;
      } else if (*v == "DEBUG") {
        dst.log_level = core::management::eventing::function_log_level::debug;
      } else if (*v == "TRACE") {
        dst.log_level = core::management::eventing::function_log_level::trace;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid logLevel: {}", *v) } };
      }
    }

    if (auto [e, v] = cb_get_string(settings, "languageCompatibility"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "6.0.0") {
        dst.language_compatibility =
          core::management::eventing::function_language_compatibility::version_6_0_0;
      } else if (*v == "6.5.0") {
        dst.language_compatibility =
          core::management::eventing::function_language_compatibility::version_6_5_0;
      } else if (*v == "6.6.2") {
        dst.language_compatibility =
          core::management::eventing::function_language_compatibility::version_6_6_2;
      } else if (*v == "7.2.0") {
        dst.language_compatibility =
          core::management::eventing::function_language_compatibility::version_7_2_0;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid languageCompatibility: {}", *v) } };
      }
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "executionTimeout"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.execution_timeout = std::chrono::seconds{ *v };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "lcbInstCapacity"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.lcb_inst_capacity = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "lcbRetryCount"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.lcb_retry_count = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "lcbTimeout"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.lcb_timeout = std::chrono::seconds{ *v };
    }

    if (auto [e, v] = cb_get_string(settings, "queryConsistency"); e.ec) {
      return { {}, e };
    } else if (v) {
      if (*v == "notBounded") {
        dst.query_consistency = query_scan_consistency::not_bounded;
      } else if (*v == "requestPlus") {
        dst.query_consistency = query_scan_consistency::request_plus;
      } else {
        return { {},
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("invalid queryConsistency: {}", *v) } };
      }
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "numTimerPartitions"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.num_timer_partitions = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "sockBatchSize"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.sock_batch_size = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "tickDuration"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.tick_duration = std::chrono::milliseconds{ *v };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "timerContextSize"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.timer_context_size = v;
    }

    if (auto e = cb_assign_string(dst.user_prefix, settings, "userPrefix"); e.ec) {
      return { {}, e };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "bucketCacheSize"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.bucket_cache_size = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "bucketCacheAge"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.bucket_cache_age = std::chrono::milliseconds{ *v };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "curlMaxAllowedRespSize"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.curl_max_allowed_resp_size = v;
    }

    if (auto e = cb_assign_boolean(dst.query_prepare_all, settings, "queryPrepareAll"); e.ec) {
      return { {}, e };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "workerCount"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.worker_count = v;
    }

    if (auto e = cb_assign_vector_of_strings(dst.handler_headers, settings, "handlerHeaders");
        e.ec) {
      return { {}, e };
    }

    if (auto e = cb_assign_vector_of_strings(dst.handler_footers, settings, "handlerFooters");
        e.ec) {
      return { {}, e };
    }

    if (auto e = cb_assign_boolean(dst.enable_app_log_rotation, settings, "enableAppLogRotation");
        e.ec) {
      return { {}, e };
    }

    if (auto e = cb_assign_string(dst.app_log_dir, settings, "appLogDir"); e.ec) {
      return { {}, e };
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "appLogMaxSize"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.app_log_max_size = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "appLogMaxFiles"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.app_log_max_files = v;
    }

    if (auto [e, v] = cb_get_integer<std::int64_t>(settings, "checkpointInterval"); e.ec) {
      return { {}, e };
    } else if (v) {
      dst.checkpoint_interval = std::chrono::seconds{ *v };
    }
  }

  return { std::move(result), {} };
}

void
eventing_function_to_zval(zval* return_value, const core::management::eventing::function& function)
{
  array_init(return_value);
  add_assoc_stringl(return_value, "name", function.name.data(), function.name.size());
  add_assoc_stringl(return_value, "code", function.code.data(), function.code.size());

  zval meta_ks;
  eventing_keyspace_to_zval(&meta_ks, function.metadata_keyspace);
  add_assoc_zval(return_value, "metadataKeyspace", &meta_ks);

  zval src_ks;
  eventing_keyspace_to_zval(&src_ks, function.source_keyspace);
  add_assoc_zval(return_value, "sourceKeyspace", &src_ks);

  if (function.version) {
    add_assoc_stringl(return_value, "version", function.version->data(), function.version->size());
  }
  if (function.enforce_schema) {
    add_assoc_bool(return_value, "enforceSchema", function.enforce_schema.value());
  }
  if (function.handler_uuid) {
    add_assoc_long(return_value, "handlerUuid", static_cast<zend_long>(*function.handler_uuid));
  }
  if (function.function_instance_id) {
    add_assoc_stringl(return_value,
                      "functionInstanceId",
                      function.function_instance_id->data(),
                      function.function_instance_id->size());
  }

  zval buckets;
  array_init_size(&buckets, function.bucket_bindings.size());
  for (const auto& binding : function.bucket_bindings) {
    zval entry;
    array_init(&entry);
    add_assoc_stringl(&entry, "alias", binding.alias.data(), binding.alias.size());
    zval ks;
    eventing_keyspace_to_zval(&ks, binding.name);
    add_assoc_zval(&entry, "keyspace", &ks);
    switch (binding.access) {
      case core::management::eventing::function_bucket_access::read_only:
        add_assoc_string(&entry, "access", "readOnly");
        break;
      case core::management::eventing::function_bucket_access::read_write:
        add_assoc_string(&entry, "access", "readWrite");
        break;
    }
    add_next_index_zval(&buckets, &entry);
  }
  add_assoc_zval(return_value, "bucketBindings", &buckets);

  zval urls;
  array_init_size(&urls, function.url_bindings.size());
  for (const auto& binding : function.url_bindings) {
    zval entry;
    array_init(&entry);
    add_assoc_stringl(&entry, "alias", binding.alias.data(), binding.alias.size());
    add_assoc_stringl(&entry, "hostname", binding.hostname.data(), binding.hostname.size());
    add_assoc_bool(&entry, "allowCookies", binding.allow_cookies);
    add_assoc_bool(&entry, "validateSslCertificate", binding.validate_ssl_certificate);

    zval auth;
    array_init(&auth);
    if (std::holds_alternative<core::management::eventing::function_url_no_auth>(binding.auth)) {
      add_assoc_string(&auth, "authType", "no-auth");
    } else if (const auto* basic =
                 std::get_if<core::management::eventing::function_url_auth_basic>(&binding.auth)) {
      add_assoc_string(&auth, "authType", "basic");
      add_assoc_stringl(&auth, "username", basic->username.data(), basic->username.size());
      if (!is_masked_secret(basic->password)) {
        add_assoc_stringl(&auth, "password", basic->password.data(), basic->password.size());
      }
    } else if (const auto* digest =
                 std::get_if<core::management::eventing::function_url_auth_digest>(&binding.auth)) {
      add_assoc_string(&auth, "authType", "digest");
      add_assoc_stringl(&auth, "username", digest->username.data(), digest->username.size());
      if (!is_masked_secret(digest->password)) {
        add_assoc_stringl(&auth, "password", digest->password.data(), digest->password.size());
      }
    } else if (const auto* bearer =
                 std::get_if<core::management::eventing::function_url_auth_bearer>(&binding.auth)) {
      add_assoc_string(&auth, "authType", "bearer");
      if (!is_masked_secret(bearer->key)) {
        add_assoc_stringl(&auth, "bearerKey", bearer->key.data(), bearer->key.size());
      }
    }
    add_assoc_zval(&entry, "auth", &auth);
    add_next_index_zval(&urls, &entry);
  }
  add_assoc_zval(return_value, "urlBindings", &urls);

  zval constants;
  array_init_size(&constants, function.constant_bindings.size());
  for (const auto& binding : function.constant_bindings) {
    zval entry;
    array_init(&entry);
    add_assoc_stringl(&entry, "alias", binding.alias.data(), binding.alias.size());
    add_assoc_stringl(&entry, "literal", binding.literal.data(), binding.literal.size());
    add_next_index_zval(&constants, &entry);
  }
  add_assoc_zval(return_value, "constantBindings", &constants);

  zval settings;
  array_init(&settings);
  const auto& src = function.settings;
  if (src.cpp_worker_count) {
    add_assoc_long(
      &settings, "cppWorkerThreadCount", static_cast<zend_long>(*src.cpp_worker_count));
  }
  if (src.dcp_stream_boundary) {
    switch (*src.dcp_stream_boundary) {
      case core::management::eventing::function_dcp_boundary::everything:
        add_assoc_string(&settings, "dcpStreamBoundary", "everything");
        break;
      case core::management::eventing::function_dcp_boundary::from_now:
        add_assoc_string(&settings, "dcpStreamBoundary", "from_now");
        break;
    }
  }
  if (src.description) {
    add_assoc_stringl(&settings, "description", src.description->data(), src.description->size());
  }
  if (src.deployment_status) {
    switch (*src.deployment_status) {
      case core::management::eventing::function_deployment_status::deployed:
        add_assoc_string(&settings, "deploymentStatus", "deployed");
        break;
      case core::management::eventing::function_deployment_status::undeployed:
        add_assoc_string(&settings, "deploymentStatus", "undeployed");
        break;
    }
  }
  if (src.processing_status) {
    switch (*src.processing_status) {
      case core::management::eventing::function_processing_status::running:
        add_assoc_string(&settings, "processingStatus", "running");
        break;
      case core::management::eventing::function_processing_status::paused:
        add_assoc_string(&settings, "processingStatus", "paused");
        break;
    }
  }
  if (src.log_level) {
    switch (*src.log_level) {
      case core::management::eventing::function_log_level::info:
        add_assoc_string(&settings, "logLevel", "INFO");
        break;
      case core::management::eventing::function_log_level::error:
        add_assoc_string(&settings, "logLevel", "ERROR");
        break;
      case core::management::eventing::function_log_level::warning:
        add_assoc_string(&settings, "logLevel", "WARNING");
        break;
      case core::management::eventing::function_log_level::debug:
        add_assoc_string(&settings, "logLevel", "DEBUG");
        break;
      case core::management::eventing::function_log_level::trace:
        add_assoc_string(&settings, "logLevel", "TRACE");
        break;
    }
  }
  if (src.language_compatibility) {
    switch (*src.language_compatibility) {
      case core::management::eventing::function_language_compatibility::version_6_0_0:
        add_assoc_string(&settings, "languageCompatibility", "6.0.0");
        break;
      case core::management::eventing::function_language_compatibility::version_6_5_0:
        add_assoc_string(&settings, "languageCompatibility", "6.5.0");
        break;
      case core::management::eventing::function_language_compatibility::version_6_6_2:
        add_assoc_string(&settings, "languageCompatibility", "6.6.2");
        break;
      case core::management::eventing::function_language_compatibility::version_7_2_0:
        add_assoc_string(&settings, "languageCompatibility", "7.2.0");
        break;
    }
  }
  if (src.execution_timeout) {
    add_assoc_long(
      &settings, "executionTimeout", static_cast<zend_long>(src.execution_timeout->count()));
  }
  if (src.lcb_inst_capacity) {
    add_assoc_long(&settings, "lcbInstCapacity", static_cast<zend_long>(*src.lcb_inst_capacity));
  }
  if (src.lcb_retry_count) {
    add_assoc_long(&settings, "lcbRetryCount", static_cast<zend_long>(*src.lcb_retry_count));
  }
  if (src.lcb_timeout) {
    add_assoc_long(&settings, "lcbTimeout", static_cast<zend_long>(src.lcb_timeout->count()));
  }
  if (src.query_consistency) {
    switch (*src.query_consistency) {
      case query_scan_consistency::not_bounded:
        add_assoc_string(&settings, "queryConsistency", "notBounded");
        break;
      case query_scan_consistency::request_plus:
        add_assoc_string(&settings, "queryConsistency", "requestPlus");
        break;
    }
  }
  if (src.num_timer_partitions) {
    add_assoc_long(
      &settings, "numTimerPartitions", static_cast<zend_long>(*src.num_timer_partitions));
  }
  if (src.sock_batch_size) {
    add_assoc_long(&settings, "sockBatchSize", static_cast<zend_long>(*src.sock_batch_size));
  }
  if (src.tick_duration) {
    add_assoc_long(&settings, "tickDuration", static_cast<zend_long>(src.tick_duration->count()));
  }
  if (src.timer_context_size) {
    add_assoc_long(&settings, "timerContextSize", static_cast<zend_long>(*src.timer_context_size));
  }
  if (src.user_prefix) {
    add_assoc_stringl(&settings, "userPrefix", src.user_prefix->data(), src.user_prefix->size());
  }
  if (src.bucket_cache_size) {
    add_assoc_long(&settings, "bucketCacheSize", static_cast<zend_long>(*src.bucket_cache_size));
  }
  if (src.bucket_cache_age) {
    add_assoc_long(
      &settings, "bucketCacheAge", static_cast<zend_long>(src.bucket_cache_age->count()));
  }
  if (src.curl_max_allowed_resp_size) {
    add_assoc_long(
      &settings, "curlMaxAllowedRespSize", static_cast<zend_long>(*src.curl_max_allowed_resp_size));
  }
  if (src.query_prepare_all) {
    add_assoc_bool(&settings, "queryPrepareAll", *src.query_prepare_all);
  }
  if (src.worker_count) {
    add_assoc_long(&settings, "workerCount", static_cast<zend_long>(*src.worker_count));
  }
  if (!src.handler_headers.empty()) {
    zval headers;
    array_init_size(&headers, src.handler_headers.size());
    for (const auto& header : src.handler_headers) {
      add_next_index_stringl(&headers, header.data(), header.size());
    }
    add_assoc_zval(&settings, "handlerHeaders", &headers);
  }
  if (!src.handler_footers.empty()) {
    zval footers;
    array_init_size(&footers, src.handler_footers.size());
    for (const auto& footer : src.handler_footers) {
      add_next_index_stringl(&footers, footer.data(), footer.size());
    }
    add_assoc_zval(&settings, "handlerFooters", &footers);
  }
  if (src.enable_app_log_rotation) {
    add_assoc_bool(&settings, "enableAppLogRotation", *src.enable_app_log_rotation);
  }
  if (src.app_log_dir) {
    add_assoc_stringl(&settings, "appLogDir", src.app_log_dir->data(), src.app_log_dir->size());
  }
  if (src.app_log_max_size) {
    add_assoc_long(&settings, "appLogMaxSize", static_cast<zend_long>(*src.app_log_max_size));
  }
  if (src.app_log_max_files) {
    add_assoc_long(&settings, "appLogMaxFiles", static_cast<zend_long>(*src.app_log_max_files));
  }
  if (src.checkpoint_interval) {
    add_assoc_long(
      &settings, "checkpointInterval", static_cast<zend_long>(src.checkpoint_interval->count()));
  }
  add_assoc_zval(return_value, "settings", &settings);
}

void
eventing_status_to_zval(zval* return_value, const core::management::eventing::status& status)
{
  array_init(return_value);
  add_assoc_long(
    return_value, "numEventingNodes", static_cast<zend_long>(status.num_eventing_nodes));

  zval functions;
  array_init_size(&functions, status.functions.size());
  for (const auto& fn : status.functions) {
    zval entry;
    array_init(&entry);
    add_assoc_stringl(&entry, "name", fn.name.data(), fn.name.size());
    switch (fn.status) {
      case core::management::eventing::function_status::undeployed:
        add_assoc_string(&entry, "status", "undeployed");
        break;
      case core::management::eventing::function_status::undeploying:
        add_assoc_string(&entry, "status", "undeploying");
        break;
      case core::management::eventing::function_status::deploying:
        add_assoc_string(&entry, "status", "deploying");
        break;
      case core::management::eventing::function_status::deployed:
        add_assoc_string(&entry, "status", "deployed");
        break;
      case core::management::eventing::function_status::paused:
        add_assoc_string(&entry, "status", "paused");
        break;
      case core::management::eventing::function_status::pausing:
        add_assoc_string(&entry, "status", "pausing");
        break;
      case core::management::eventing::function_status::resuming:
        add_assoc_string(&entry, "status", "resuming");
        break;
      case core::management::eventing::function_status::unknown:
        add_assoc_string(&entry, "status", "unknown");
        break;
    }
    add_assoc_long(
      &entry, "numBootstrappingNodes", static_cast<zend_long>(fn.num_bootstrapping_nodes));
    add_assoc_long(&entry, "numDeployedNodes", static_cast<zend_long>(fn.num_deployed_nodes));
    switch (fn.deployment_status) {
      case core::management::eventing::function_deployment_status::deployed:
        add_assoc_string(&entry, "deploymentStatus", "deployed");
        break;
      case core::management::eventing::function_deployment_status::undeployed:
        add_assoc_string(&entry, "deploymentStatus", "undeployed");
        break;
    }
    switch (fn.processing_status) {
      case core::management::eventing::function_processing_status::running:
        add_assoc_string(&entry, "processingStatus", "running");
        break;
      case core::management::eventing::function_processing_status::paused:
        add_assoc_string(&entry, "processingStatus", "paused");
        break;
    }
    add_next_index_zval(&functions, &entry);
  }
  add_assoc_zval(return_value, "functions", &functions);
}
} // namespace couchbase::php
