/**
 * Copyright 2026-Present Couchbase, Inc.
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

#include "common.hxx"
#include "conversational_query_resource.hxx"
#include "conversion_utilities.hxx"

#include <core/cluster.hxx>
#include <core/conversational_query/component.hxx>
#include <core/conversational_query/encoding.hxx>
#include <core/conversational_query/handle.hxx>
#include <core/conversational_query/response.hxx>
#include <core/conversational_query/stream.hxx>
#include <core/conversational_query/types.hxx>
#include <core/error_context/conversational_query.hxx>
#include <core/impl/chat_state.hxx>
#include <core/tracing/wrapper_sdk_tracer.hxx>

#include <couchbase/error_codes.hxx>
#include <couchbase/retry_reason.hxx>

#include <spdlog/fmt/bundled/core.h>

#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace couchbase::php
{
namespace
{
namespace cq = couchbase::core::conversational_query;

int conversational_chat_destructor_id_{ 0 };

auto
retry_reason_to_string(retry_reason reason) -> std::string
{
  switch (reason) {
    case retry_reason::do_not_retry:
      return "do_not_retry";
    case retry_reason::socket_not_available:
      return "socket_not_available";
    case retry_reason::service_not_available:
      return "service_not_available";
    case retry_reason::node_not_available:
      return "node_not_available";
    case retry_reason::key_value_not_my_vbucket:
      return "key_value_not_my_vbucket";
    case retry_reason::key_value_collection_outdated:
      return "key_value_collection_outdated";
    case retry_reason::key_value_error_map_retry_indicated:
      return "key_value_error_map_retry_indicated";
    case retry_reason::key_value_locked:
      return "key_value_locked";
    case retry_reason::key_value_temporary_failure:
      return "key_value_temporary_failure";
    case retry_reason::key_value_sync_write_in_progress:
      return "key_value_sync_write_in_progress";
    case retry_reason::key_value_sync_write_re_commit_in_progress:
      return "key_value_sync_write_re_commit_in_progress";
    case retry_reason::service_response_code_indicated:
      return "service_response_code_indicated";
    case retry_reason::socket_closed_while_in_flight:
      return "socket_closed_while_in_flight";
    case retry_reason::circuit_breaker_open:
      return "circuit_breaker_open";
    case retry_reason::query_prepared_statement_failure:
      return "query_prepared_statement_failure";
    case retry_reason::query_index_not_found:
      return "query_index_not_found";
    case retry_reason::analytics_temporary_failure:
      return "analytics_temporary_failure";
    case retry_reason::search_too_many_requests:
      return "search_too_many_requests";
    case retry_reason::views_temporary_failure:
      return "views_temporary_failure";
    case retry_reason::views_no_active_partition:
      return "views_no_active_partition";
    case retry_reason::unknown:
      return "unknown";
  }
  return "unexpected";
}

void
core_span_to_zval(const std::shared_ptr<core::tracing::wrapper_sdk_span>& span, zval* result)
{
  array_init(result);

  add_assoc_string(result, "name", span->name().c_str());

  zval attributes;
  array_init(&attributes);
  for (const auto& [key, value] : span->uint_tags()) {
    add_assoc_long(&attributes, key.c_str(), static_cast<zend_long>(value));
  }
  for (const auto& [key, value] : span->string_tags()) {
    add_assoc_string(&attributes, key.c_str(), value.c_str());
  }
  for (const auto& [key, value] : span->bool_tags()) {
    add_assoc_bool(&attributes, key.c_str(), value);
  }
  add_assoc_zval(result, "attributes", &attributes);

  auto start_ns =
    std::chrono::duration_cast<std::chrono::nanoseconds>(span->start_time().time_since_epoch())
      .count();
  add_assoc_long(result, "start_timestamp", static_cast<zend_long>(start_ns));

  auto end_ns =
    std::chrono::duration_cast<std::chrono::nanoseconds>(span->end_time().time_since_epoch())
      .count();
  add_assoc_long(result, "end_timestamp", static_cast<zend_long>(end_ns));

  zval children;
  auto child_spans = span->children();
  array_init_size(&children, child_spans.size());
  for (const auto& child : child_spans) {
    zval child_zval;
    core_span_to_zval(child, &child_zval);
    add_next_index_zval(&children, &child_zval);
  }
  add_assoc_zval(result, "children", &children);
}

void
populate_core_spans_array(const std::shared_ptr<core::tracing::wrapper_sdk_span>& parent_span,
                          zval* spans_array)
{
  if (!parent_span || spans_array == nullptr) {
    return;
  }

  ZVAL_DEREF(spans_array);

  if (Z_TYPE_P(spans_array) == IS_NULL) {
    return;
  }

  SEPARATE_ARRAY(spans_array);

  auto children = parent_span->children();
  for (const auto& child : children) {
    zval child_span_zval;
    core_span_to_zval(child, &child_span_zval);
    add_next_index_zval(spans_array, &child_span_zval);
  }
}

auto
build_error_context(const core::error_context::conversational_query& ctx)
  -> conversational_query_error_context
{
  conversational_query_error_context out;
  out.client_context_id = ctx.base.client_context_id;
  out.statement = ctx.base.statement;
  out.parameters = ctx.base.parameters;
  out.first_error_code = ctx.base.first_error_code;
  out.first_error_message = ctx.base.first_error_message;
  out.first_error_reason_code = ctx.base.first_error_reason_code;
  out.first_error_reason_message = ctx.base.first_error_reason_message;
  out.http_status = ctx.base.http_status;
  out.http_body = ctx.base.http_body;
  out.retry_attempts = ctx.base.retry_attempts;
  out.last_dispatched_to = ctx.base.last_dispatched_to;
  out.last_dispatched_from = ctx.base.last_dispatched_from;
  if (!ctx.base.retry_reasons.empty()) {
    for (const auto& reason : ctx.base.retry_reasons) {
      out.retry_reasons.insert(retry_reason_to_string(reason));
    }
  }
  out.operation = ctx.operation;
  out.chat_id = ctx.chat_id;
  out.owner = ctx.owner;
  return out;
}

auto
extract_keyspaces(const zval* keyspaces) -> std::pair<std::vector<cq::keyspace>, core_error_info>
{
  if (keyspaces == nullptr || Z_TYPE_P(keyspaces) != IS_ARRAY) {
    return { {}, { errc::common::invalid_argument, ERROR_LOCATION, "keyspaces must be an array" } };
  }
  const auto count = zend_hash_num_elements(Z_ARRVAL_P(keyspaces));
  if (count == 0) {
    return { {},
             { errc::common::invalid_argument, ERROR_LOCATION, "keyspaces must not be empty" } };
  }

  std::vector<cq::keyspace> out;
  out.reserve(count);

  const zval* item = nullptr;
  ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(keyspaces), item)
  {
    if (item == nullptr || Z_TYPE_P(item) != IS_ARRAY) {
      return {
        {}, { errc::common::invalid_argument, ERROR_LOCATION, "keyspace entry must be an array" }
      };
    }
    auto [e1, bucket] = cb_get_string(item, "bucketName");
    if (e1.ec || !bucket) {
      return { {},
               e1.ec ? e1
                     : core_error_info{ errc::common::invalid_argument,
                                        ERROR_LOCATION,
                                        "keyspace bucketName must be a string" } };
    }
    auto [e2, scope] = cb_get_string(item, "scopeName");
    if (e2.ec || !scope) {
      return { {},
               e2.ec ? e2
                     : core_error_info{ errc::common::invalid_argument,
                                        ERROR_LOCATION,
                                        "keyspace scopeName must be a string" } };
    }
    auto [e3, collection] = cb_get_string(item, "collectionName");
    if (e3.ec || !collection) {
      return { {},
               e3.ec ? e3
                     : core_error_info{ errc::common::invalid_argument,
                                        ERROR_LOCATION,
                                        "keyspace collectionName must be a string" } };
    }
    out.push_back(
      { std::move(bucket.value()), std::move(scope.value()), std::move(collection.value()) });
  }
  ZEND_HASH_FOREACH_END();

  return { std::move(out), {} };
}

auto
extract_output(const zval* options) -> std::pair<std::optional<cq::output>, core_error_info>
{
  auto [e, value] = cb_get_string(options, "output");
  if (e.ec) {
    return { std::nullopt, e };
  }
  if (!value) {
    return { std::nullopt, {} };
  }
  if (value.value() == "sqlpp") {
    return { cq::output::sqlpp, {} };
  }
  if (value.value() == "ftsSqlpp") {
    return { cq::output::fts_sqlpp, {} };
  }
  if (value.value() == "jsUdf") {
    return { cq::output::js_udf, {} };
  }
  return { std::nullopt,
           { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unexpected conversational output: {}", value.value()) } };
}

auto
extract_optional_duration_ms(const zval* options, std::string_view name)
  -> std::pair<std::optional<std::chrono::milliseconds>, core_error_info>
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return { std::nullopt, {} };
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return { std::nullopt,
             { errc::common::invalid_argument, ERROR_LOCATION, "expected array for options" } };
  }
  const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), name.data(), name.size());
  if (value == nullptr || Z_TYPE_P(value) == IS_NULL) {
    return { std::nullopt, {} };
  }
  if (Z_TYPE_P(value) != IS_LONG) {
    return { std::nullopt,
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("expected {} to be an integer", name) } };
  }
  if (Z_LVAL_P(value) < 0) {
    return { std::nullopt,
             { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("expected {} to be non-negative", name) } };
  }
  return { std::chrono::milliseconds{ Z_LVAL_P(value) }, {} };
}

auto
extract_json_string_map(const zval* options,
                        std::string_view field_name,
                        std::map<std::string, core::json_string, std::less<>>& out)
  -> core_error_info
{
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return {};
  }
  const zval* map_val =
    zend_symtable_str_find(Z_ARRVAL_P(options), field_name.data(), field_name.size());
  if (map_val == nullptr || Z_TYPE_P(map_val) == IS_NULL) {
    return {};
  }
  if (Z_TYPE_P(map_val) != IS_ARRAY) {
    return { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("expected {} to be an array", field_name) };
  }
  const zend_string* key = nullptr;
  const zval* item = nullptr;
  ZEND_HASH_FOREACH_STR_KEY_VAL(Z_ARRVAL_P(map_val), key, item)
  {
    if (key == nullptr || item == nullptr || Z_TYPE_P(item) != IS_STRING) {
      return { errc::common::invalid_argument,
               ERROR_LOCATION,
               fmt::format("expected {} entries to map string keys to JSON strings", field_name) };
    }
    out.emplace(cb_string_new(key), core::json_string{ cb_string_new(item) });
  }
  ZEND_HASH_FOREACH_END();
  return {};
}

auto
extract_model_options(const zval* model_val) -> std::pair<cq::model_options, core_error_info>
{
  if (model_val == nullptr || Z_TYPE_P(model_val) != IS_ARRAY) {
    return { {},
             { errc::common::invalid_argument, ERROR_LOCATION, "model options must be an array" } };
  }
  cq::model_options model{};
  if (auto e = cb_assign_string(model.provider, model_val, "provider"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(model.name, model_val, "name"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_string(model.endpoint, model_val, "endpoint"); e.ec) {
    return { {}, e };
  }
  if (auto e = cb_assign_boolean(model.moderation, model_val, "moderation"); e.ec) {
    return { {}, e };
  }
  if (const zval* limit =
        zend_symtable_str_find(Z_ARRVAL_P(model_val), ZEND_STRL("outputTokenLimit"));
      limit != nullptr && Z_TYPE_P(limit) != IS_NULL) {
    if (Z_TYPE_P(limit) != IS_LONG || Z_LVAL_P(limit) < 0) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "outputTokenLimit must be a non-negative integer" } };
    }
    model.output_token_limit = static_cast<std::uint64_t>(Z_LVAL_P(limit));
  }
  if (auto e = extract_json_string_map(model_val, "raw", model.raw); e.ec) {
    return { {}, e };
  }
  return { std::move(model), {} };
}

auto
extract_model_credential(const zval* cred_val) -> std::pair<cq::model_credential, core_error_info>
{
  if (cred_val == nullptr || Z_TYPE_P(cred_val) != IS_ARRAY) {
    return { {},
             { errc::common::invalid_argument, ERROR_LOCATION, "credential must be an array" } };
  }
  auto [e, type] = cb_get_string(cred_val, "type");
  if (e.ec || !type) {
    return { {},
             e.ec ? e
                  : core_error_info{ errc::common::invalid_argument,
                                     ERROR_LOCATION,
                                     "credential type must be a string" } };
  }
  if (type.value() == "capella") {
    auto [e1, email] = cb_get_string(cred_val, "email");
    auto [e2, password] = cb_get_string(cred_val, "password");
    auto [e3, org_id] = cb_get_string(cred_val, "organizationId");
    if (e1.ec || e2.ec || e3.ec || !email || !password || !org_id) {
      return { {},
               { errc::common::invalid_argument,
                 ERROR_LOCATION,
                 "capella credential email, password, and organizationId must be strings" } };
    }
    return { cq::capella_credential{
               std::move(email.value()), std::move(password.value()), std::move(org_id.value()) },
             {} };
  }
  if (type.value() == "credentialStore") {
    auto [e1, name] = cb_get_string(cred_val, "credentialName");
    if (e1.ec || !name) {
      return {
        {}, { errc::common::invalid_argument, ERROR_LOCATION, "credentialName must be a string" }
      };
    }
    return { cq::credential_store_credential{ std::move(name.value()) }, {} };
  }
  if (type.value() == "apiKey") {
    auto [e1, key] = cb_get_string(cred_val, "key");
    if (e1.ec || !key) {
      return { {},
               { errc::common::invalid_argument, ERROR_LOCATION, "apiKey key must be a string" } };
    }
    return { cq::api_key_credential{ std::move(key.value()) }, {} };
  }
  return { {},
           { errc::common::invalid_argument,
             ERROR_LOCATION,
             fmt::format("unexpected credential type: {}", type.value()) } };
}

auto
extract_model_inputs(const zval* options) -> std::pair<cq::model_inputs, core_error_info>
{
  cq::model_inputs inputs{};
  if (options == nullptr || Z_TYPE_P(options) == IS_NULL) {
    return { std::move(inputs), {} };
  }
  if (Z_TYPE_P(options) != IS_ARRAY) {
    return { {}, { errc::common::invalid_argument, ERROR_LOCATION, "options must be an array" } };
  }
  if (const zval* model_val = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("model"));
      model_val != nullptr && Z_TYPE_P(model_val) != IS_NULL) {
    auto [model, e] = extract_model_options(model_val);
    if (e.ec) {
      return { {}, e };
    }
    inputs.model = std::move(model);
  }
  if (const zval* cred_val = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("credential"));
      cred_val != nullptr && Z_TYPE_P(cred_val) != IS_NULL) {
    auto [cred, e] = extract_model_credential(cred_val);
    if (e.ec) {
      return { {}, e };
    }
    inputs.credential = std::move(cred);
  }
  return { std::move(inputs), {} };
}

auto
extract_query_controls(const zval* options, connection_handle* connection, zval* spans) -> std::
  tuple<cq::query_controls, std::shared_ptr<core::tracing::wrapper_sdk_span>, core_error_info>
{
  cq::query_controls controls{};
  if (options != nullptr && Z_TYPE_P(options) != IS_NULL) {
    if (Z_TYPE_P(options) != IS_ARRAY) {
      return { {},
               nullptr,
               { errc::common::invalid_argument, ERROR_LOCATION, "options must be an array" } };
    }
    if (auto e = cb_assign_string(controls.client_context_id, options, "clientContextId"); e.ec) {
      return { {}, nullptr, e };
    }
    if (auto e = cb_assign_boolean(controls.metrics, options, "metrics"); e.ec) {
      return { {}, nullptr, e };
    }
    if (auto e = cb_assign_boolean(controls.use_replica, options, "useReplica"); e.ec) {
      return { {}, nullptr, e };
    }
    if (auto [sw, e] = extract_optional_duration_ms(options, "scanWait"); e.ec) {
      return { {}, nullptr, e };
    } else {
      controls.scan_wait = sw;
    }
    if (auto [t, e] = extract_optional_duration_ms(options, "timeoutMilliseconds"); e.ec) {
      return { {}, nullptr, e };
    } else {
      controls.timeout = t;
    }
    if (auto [e, profile] = cb_get_string(options, "profile"); e.ec) {
      return { {}, nullptr, e };
    } else if (profile) {
      if (profile.value() == "off") {
        controls.profile = query_profile::off;
      } else if (profile.value() == "phases") {
        controls.profile = query_profile::phases;
      } else if (profile.value() == "timings") {
        controls.profile = query_profile::timings;
      } else {
        return { {},
                 nullptr,
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("unexpected query profile: {}", profile.value()) } };
      }
    }
    if (auto [e, sc] = cb_get_string(options, "scanConsistency"); e.ec) {
      return { {}, nullptr, e };
    } else if (sc) {
      if (sc.value() == "notBounded") {
        controls.scan_consistency = query_scan_consistency::not_bounded;
      } else if (sc.value() == "requestPlus") {
        controls.scan_consistency = query_scan_consistency::request_plus;
      } else {
        return { {},
                 nullptr,
                 { errc::common::invalid_argument,
                   ERROR_LOCATION,
                   fmt::format("unexpected scanConsistency: {}", sc.value()) } };
      }
    }
    if (const zval* cw = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("consistentWith"));
        cw != nullptr && Z_TYPE_P(cw) != IS_NULL) {
      if (Z_TYPE_P(cw) != IS_ARRAY) {
        return {
          {},
          nullptr,
          { errc::common::invalid_argument, ERROR_LOCATION, "consistentWith must be an array" }
        };
      }
      const zval* item = nullptr;
      ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(cw), item)
      {
        std::uint64_t partition_uuid{ 0 };
        std::uint64_t sequence_number{ 0 };
        std::uint16_t partition_id{ 0 };
        std::string bucket_name{};
        if (auto e = cb_assign_integer(partition_id, item, "partitionId"); e.ec) {
          return { {}, nullptr, e };
        }
        if (auto e = cb_assign_integer(partition_uuid, item, "partitionUuid"); e.ec) {
          return { {}, nullptr, e };
        }
        if (auto e = cb_assign_integer(sequence_number, item, "sequenceNumber"); e.ec) {
          return { {}, nullptr, e };
        }
        if (auto e = cb_assign_string(bucket_name, item, "bucketName"); e.ec) {
          return { {}, nullptr, e };
        }
        controls.mutation_state.emplace_back(
          partition_uuid, sequence_number, partition_id, std::move(bucket_name));
      }
      ZEND_HASH_FOREACH_END();
    }
    if (auto e = extract_json_string_map(options, "raw", controls.raw); e.ec) {
      return { {}, nullptr, e };
    }
  }

  std::shared_ptr<core::tracing::wrapper_sdk_span> parent_span{};
  if (connection->buffering_core_spans() && spans != nullptr) {
    parent_span = std::make_shared<core::tracing::wrapper_sdk_span>();
    controls.parent_span = parent_span;
  }
  return { std::move(controls), std::move(parent_span), {} };
}

auto
extract_lifecycle_controls(const zval* options, connection_handle* connection, zval* spans) -> std::
  tuple<cq::lifecycle_controls, std::shared_ptr<core::tracing::wrapper_sdk_span>, core_error_info>
{
  cq::lifecycle_controls controls{};
  if (auto [t, e] = extract_optional_duration_ms(options, "timeoutMilliseconds"); e.ec) {
    return { {}, nullptr, e };
  } else {
    controls.timeout = t;
  }

  std::shared_ptr<core::tracing::wrapper_sdk_span> parent_span{};
  if (connection->buffering_core_spans() && spans != nullptr) {
    parent_span = std::make_shared<core::tracing::wrapper_sdk_span>();
    controls.parent_span = parent_span;
  }
  return { std::move(controls), std::move(parent_span), {} };
}

void
chat_handle_to_zval(zval* return_value, const cq::chat_handle& handle)
{
  array_init(return_value);
  add_assoc_stringl(return_value, "chatId", handle.chat_id.data(), handle.chat_id.size());
  if (handle.owner) {
    add_assoc_stringl(
      return_value, "owner", handle.owner.value().data(), handle.owner.value().size());
  } else {
    add_assoc_null(return_value, "owner");
  }
}

void
token_usage_to_zval(zval* out, const cq::token_usage& usage)
{
  array_init(out);
  if (usage.prompt_tokens) {
    add_assoc_long(out, "promptTokens", static_cast<zend_long>(usage.prompt_tokens.value()));
  }
  if (usage.completion_tokens) {
    add_assoc_long(
      out, "completionTokens", static_cast<zend_long>(usage.completion_tokens.value()));
  }
  if (usage.total_tokens) {
    add_assoc_long(out, "totalTokens", static_cast<zend_long>(usage.total_tokens.value()));
  }
}

void
meta_to_zval(zval* out,
             const core::operations::query_response::query_meta_data& meta,
             const cq::response_fields& fields)
{
  array_init(out);
  const std::string& status = meta.status.empty() ? std::string{ "unknown" } : meta.status;
  add_assoc_stringl(out, "status", status.data(), status.size());
  add_assoc_stringl(out, "requestId", meta.request_id.data(), meta.request_id.size());
  add_assoc_stringl(
    out, "clientContextId", meta.client_context_id.data(), meta.client_context_id.size());
  if (meta.profile) {
    add_assoc_stringl(out, "profile", meta.profile.value().data(), meta.profile.value().size());
  }
  if (meta.metrics) {
    zval metrics;
    array_init(&metrics);
    add_assoc_long(&metrics, "errorCount", static_cast<zend_long>(meta.metrics->error_count));
    add_assoc_long(&metrics, "mutationCount", static_cast<zend_long>(meta.metrics->mutation_count));
    add_assoc_long(&metrics, "resultCount", static_cast<zend_long>(meta.metrics->result_count));
    add_assoc_long(&metrics, "resultSize", static_cast<zend_long>(meta.metrics->result_size));
    add_assoc_long(&metrics, "sortCount", static_cast<zend_long>(meta.metrics->sort_count));
    add_assoc_long(&metrics, "warningCount", static_cast<zend_long>(meta.metrics->warning_count));
    add_assoc_long(
      &metrics,
      "elapsedTime",
      static_cast<zend_long>(
        std::chrono::duration_cast<std::chrono::milliseconds>(meta.metrics->elapsed_time).count()));
    add_assoc_long(&metrics,
                   "executionTime",
                   static_cast<zend_long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                            meta.metrics->execution_time)
                                            .count()));
    add_assoc_zval(out, "metrics", &metrics);
  }
  if (meta.warnings && !meta.warnings->empty()) {
    zval warnings;
    array_init_size(&warnings, meta.warnings->size());
    for (const auto& w : meta.warnings.value()) {
      zval warning;
      array_init(&warning);
      add_assoc_long(&warning, "code", static_cast<zend_long>(w.code));
      add_assoc_stringl(&warning, "message", w.message.data(), w.message.size());
      add_next_index_zval(&warnings, &warning);
    }
    add_assoc_zval(out, "warnings", &warnings);
  }
  if (fields.request_tokens) {
    zval tokens;
    token_usage_to_zval(&tokens, fields.request_tokens.value());
    add_assoc_zval(out, "requestTokens", &tokens);
  }
  if (fields.chat_tokens) {
    zval tokens;
    token_usage_to_zval(&tokens, fields.chat_tokens.value());
    add_assoc_zval(out, "chatTokens", &tokens);
  }
  if (fields.natural_language_processing_time) {
    add_assoc_long(out,
                   "naturalLanguageProcessingTime",
                   static_cast<zend_long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                            fields.natural_language_processing_time.value())
                                            .count()));
  }
  if (fields.generated_statement_executed) {
    add_assoc_bool(out, "generatedStatementExecuted", fields.generated_statement_executed.value());
  }
}

void
buffered_result_to_zval(zval* return_value, const cq::buffered_result& resp)
{
  array_init(return_value);

  zval rows;
  array_init_size(&rows, resp.rows.size());
  for (const auto& row : resp.rows) {
    add_next_index_stringl(&rows, row.data(), row.size());
  }
  add_assoc_zval(return_value, "rows", &rows);

  if (resp.fields.generated_statement) {
    add_assoc_stringl(return_value,
                      "generatedStatement",
                      resp.fields.generated_statement.value().data(),
                      resp.fields.generated_statement.value().size());
  }

  zval meta;
  meta_to_zval(&meta, resp.meta, resp.fields);
  add_assoc_zval(return_value, "meta", &meta);
}

template<typename Request>
auto
run_chat_lifecycle(connection_handle* connection,
                   const std::shared_ptr<core::impl::chat_state>& state,
                   zval* return_value,
                   zval* spans,
                   const zval* options,
                   Request req,
                   const cq::chat_handle& expected,
                   void (core::cluster::*dispatch)(Request, cq::lifecycle_handler&&) const,
                   bool close_on_success,
                   const char* error_message) -> core_error_info
{
  auto [controls, parent_span, ctrl_err] = extract_lifecycle_controls(options, connection, spans);
  if (ctrl_err.ec) {
    return ctrl_err;
  }
  req.controls = std::move(controls);

  auto cluster = connection->cluster();
  std::promise<cq::lifecycle_result> promise;
  auto f = promise.get_future();
  (cluster.*dispatch)(std::move(req),
                      [state, expected, close_on_success, promise = std::move(promise)](
                        cq::lifecycle_result resp) mutable {
                        state->apply(expected, resp.next_handle);
                        if (close_on_success && !resp.ctx.base.ec) {
                          state->close();
                        }
                        promise.set_value(std::move(resp));
                      });
  auto resp = f.get();
  if (connection->buffering_core_spans() && spans != nullptr) {
    populate_core_spans_array(parent_span, spans);
  }
  if (resp.ctx.base.ec) {
    return { resp.ctx.base.ec, ERROR_LOCATION, error_message, build_error_context(resp.ctx) };
  }
  meta_to_zval(return_value, resp.meta, resp.fields);
  return {};
}
} // namespace

COUCHBASE_API
conversational_chat_resource::conversational_chat_resource(
  std::shared_ptr<core::impl::chat_state> state)
  : state_{ std::move(state) }
{
}

COUCHBASE_API
auto
conversational_chat_resource::state() const -> std::shared_ptr<core::impl::chat_state>
{
  return state_;
}

COUCHBASE_API
void
set_conversational_chat_destructor_id(int id)
{
  conversational_chat_destructor_id_ = id;
}

COUCHBASE_API
auto
get_conversational_chat_destructor_id() -> int
{
  return conversational_chat_destructor_id_;
}

COUCHBASE_API
void
destroy_conversational_chat_resource(zend_resource* res)
{
  if (res->type == conversational_chat_destructor_id_ && res->ptr != nullptr) {
    auto* handle = static_cast<conversational_chat_resource*>(res->ptr);
    res->ptr = nullptr;
    delete handle;
  }
}

COUCHBASE_API
auto
conversational_query(connection_handle* connection,
                     zval* return_value,
                     zval* spans,
                     const zend_string* prompt,
                     const zval* keyspaces,
                     const zval* options) -> core_error_info
{
  auto [extracted_keyspaces, ks_err] = extract_keyspaces(keyspaces);
  if (ks_err.ec) {
    return ks_err;
  }
  auto [model_inputs, model_err] = extract_model_inputs(options);
  if (model_err.ec) {
    return model_err;
  }
  if (const auto ec = cq::validate(model_inputs); ec) {
    return { ec, ERROR_LOCATION, "invalid conversational query model options" };
  }

  cq::one_shot_request req{};
  req.prompt = cb_string_new(prompt);
  req.keyspaces = std::move(extracted_keyspaces);
  req.model = std::move(model_inputs);
  if (options != nullptr && Z_TYPE_P(options) != IS_NULL) {
    if (auto e = cb_assign_string(req.hint, options, "hint"); e.ec) {
      return e;
    }
    if (auto e = cb_assign_boolean(req.execute, options, "execute"); e.ec) {
      return e;
    }
    if (auto [out_kind, e] = extract_output(options); e.ec) {
      return e;
    } else {
      req.output_kind = out_kind;
    }
    if (auto e = cb_assign_boolean(req.use_knowledge, options, "useKnowledge"); e.ec) {
      return e;
    }
  }

  auto [controls, parent_span, ctrl_err] = extract_query_controls(options, connection, spans);
  if (ctrl_err.ec) {
    return ctrl_err;
  }
  req.controls = std::move(controls);

  auto cluster = connection->cluster();
  std::promise<cq::buffered_result> promise;
  auto f = promise.get_future();
  cluster.conversational_query(
    std::move(req),
    [promise = std::move(promise)](cq::stream stream,
                                   core::error_context::conversational_query ctx) mutable {
      if (ctx.base.ec) {
        cq::buffered_result res{};
        res.ctx = std::move(ctx);
        promise.set_value(std::move(res));
        return;
      }
      cq::drain(std::move(stream), [promise = std::move(promise)](cq::buffered_result res) mutable {
        promise.set_value(std::move(res));
      });
    });

  auto resp = f.get();
  if (connection->buffering_core_spans() && spans != nullptr) {
    populate_core_spans_array(parent_span, spans);
  }
  if (resp.ctx.base.ec) {
    return { resp.ctx.base.ec,
             ERROR_LOCATION,
             "unable to execute conversational query",
             build_error_context(resp.ctx) };
  }
  buffered_result_to_zval(return_value, resp);
  return {};
}

COUCHBASE_API
auto
conversational_query_begin_chat(connection_handle* connection,
                                zval* spans,
                                const zval* keyspaces,
                                const zval* options) -> std::pair<zend_resource*, core_error_info>
{
  auto [extracted_keyspaces, ks_err] = extract_keyspaces(keyspaces);
  if (ks_err.ec) {
    return { nullptr, ks_err };
  }
  auto [model_inputs, model_err] = extract_model_inputs(options);
  if (model_err.ec) {
    return { nullptr, model_err };
  }
  if (const auto ec = cq::validate(model_inputs); ec) {
    return { nullptr, { ec, ERROR_LOCATION, "invalid conversational query model options" } };
  }

  cq::begin_chat_request req{};
  req.keyspaces = std::move(extracted_keyspaces);
  if (options != nullptr && Z_TYPE_P(options) != IS_NULL) {
    if (auto [t, e] = extract_optional_duration_ms(options, "inactivityTimeoutMilliseconds");
        e.ec) {
      return { nullptr, e };
    } else {
      req.inactivity_timeout = t;
    }
    if (auto e = cb_assign_boolean(req.use_knowledge, options, "useKnowledge"); e.ec) {
      return { nullptr, e };
    }
  }

  auto [controls, parent_span, ctrl_err] = extract_lifecycle_controls(options, connection, spans);
  if (ctrl_err.ec) {
    return { nullptr, ctrl_err };
  }
  req.controls = std::move(controls);

  auto cluster = connection->cluster();
  std::promise<cq::lifecycle_result> promise;
  auto f = promise.get_future();
  cluster.conversational_query_begin_chat(
    std::move(req), [promise = std::move(promise)](cq::lifecycle_result resp) mutable {
      promise.set_value(std::move(resp));
    });

  auto resp = f.get();
  if (connection->buffering_core_spans() && spans != nullptr) {
    populate_core_spans_array(parent_span, spans);
  }
  if (resp.ctx.base.ec) {
    return { nullptr,
             { resp.ctx.base.ec,
               ERROR_LOCATION,
               "unable to begin conversational chat",
               build_error_context(resp.ctx) } };
  }

  auto* resource = new conversational_chat_resource(
    std::make_shared<core::impl::chat_state>(std::move(resp.next_handle), std::move(model_inputs)));
  return { zend_register_resource(resource, conversational_chat_destructor_id_), {} };
}

COUCHBASE_API
auto
conversational_query_attach_chat(const zval* handle_val, const zval* options)
  -> std::pair<zend_resource*, core_error_info>
{
  if (handle_val == nullptr || Z_TYPE_P(handle_val) != IS_ARRAY) {
    return { nullptr,
             { errc::common::invalid_argument, ERROR_LOCATION, "handle must be an array" } };
  }

  auto [e1, chat_id] = cb_get_string(handle_val, "chatId");
  if (e1.ec || !chat_id || chat_id->empty()) {
    return { nullptr,
             e1.ec ? e1
                   : core_error_info{ errc::common::invalid_argument,
                                      ERROR_LOCATION,
                                      "chatId must be a non-empty string" } };
  }

  cq::chat_handle handle{};
  handle.chat_id = std::move(chat_id.value());
  auto [e2, owner] = cb_get_string(handle_val, "owner");
  if (e2.ec) {
    return { nullptr, e2 };
  }
  handle.owner = std::move(owner);

  auto [model_inputs, model_err] = extract_model_inputs(options);
  if (model_err.ec) {
    return { nullptr, model_err };
  }
  if (const auto ec = cq::validate(model_inputs); ec) {
    return { nullptr, { ec, ERROR_LOCATION, "invalid conversational query model options" } };
  }

  auto* resource = new conversational_chat_resource(
    std::make_shared<core::impl::chat_state>(std::move(handle), std::move(model_inputs)));
  return { zend_register_resource(resource, conversational_chat_destructor_id_), {} };
}

COUCHBASE_API
auto
conversational_query_ask(connection_handle* connection,
                         const conversational_chat_resource* chat,
                         zval* return_value,
                         zval* spans,
                         const zend_string* prompt,
                         const zval* options) -> core_error_info
{
  auto state = chat->state();
  auto [snap_ec, snapshot] = state->snapshot();
  if (snap_ec) {
    return { snap_ec, ERROR_LOCATION, "conversational query chat is closed" };
  }

  cq::ask_request req{ std::move(snapshot.first),
                       std::move(snapshot.second),
                       cb_string_new(prompt) };
  if (options != nullptr && Z_TYPE_P(options) != IS_NULL) {
    if (auto e = cb_assign_string(req.hint, options, "hint"); e.ec) {
      return e;
    }
    if (auto e = cb_assign_boolean(req.execute, options, "execute"); e.ec) {
      return e;
    }
    if (auto [out_kind, e] = extract_output(options); e.ec) {
      return e;
    } else {
      req.output_kind = out_kind;
    }
  }

  auto [controls, parent_span, ctrl_err] = extract_query_controls(options, connection, spans);
  if (ctrl_err.ec) {
    return ctrl_err;
  }
  req.controls = std::move(controls);

  auto cluster = connection->cluster();
  std::promise<cq::buffered_result> promise;
  auto f = promise.get_future();
  cluster.conversational_query_ask(
    std::move(req),
    [promise = std::move(promise)](cq::stream stream,
                                   core::error_context::conversational_query ctx) mutable {
      if (ctx.base.ec) {
        cq::buffered_result res{};
        res.ctx = std::move(ctx);
        promise.set_value(std::move(res));
        return;
      }
      cq::drain(std::move(stream), [promise = std::move(promise)](cq::buffered_result res) mutable {
        promise.set_value(std::move(res));
      });
    });

  auto resp = f.get();
  if (connection->buffering_core_spans() && spans != nullptr) {
    populate_core_spans_array(parent_span, spans);
  }
  if (resp.ctx.base.ec) {
    return { resp.ctx.base.ec,
             ERROR_LOCATION,
             "unable to execute conversational ask",
             build_error_context(resp.ctx) };
  }
  buffered_result_to_zval(return_value, resp);
  return {};
}

COUCHBASE_API
auto
conversational_query_pause(connection_handle* connection,
                           const conversational_chat_resource* chat,
                           zval* return_value,
                           zval* spans,
                           const zval* options) -> core_error_info
{
  auto state = chat->state();
  auto [snap_ec, snapshot] = state->snapshot();
  if (snap_ec) {
    return { snap_ec, ERROR_LOCATION, "conversational query chat is closed" };
  }
  const auto expected = snapshot.first;
  cq::pause_request req{ std::move(snapshot.first), std::move(snapshot.second) };
  if (options != nullptr && Z_TYPE_P(options) != IS_NULL) {
    if (auto e = cb_assign_boolean(req.summarize, options, "summarize"); e.ec) {
      return e;
    }
  }
  return run_chat_lifecycle(connection,
                            state,
                            return_value,
                            spans,
                            options,
                            std::move(req),
                            expected,
                            &core::cluster::conversational_query_pause,
                            false,
                            "unable to pause conversational chat");
}

COUCHBASE_API
auto
conversational_query_resume(connection_handle* connection,
                            const conversational_chat_resource* chat,
                            zval* return_value,
                            zval* spans,
                            const zval* options) -> core_error_info
{
  auto state = chat->state();
  auto [snap_ec, snapshot] = state->snapshot();
  if (snap_ec) {
    return { snap_ec, ERROR_LOCATION, "conversational query chat is closed" };
  }
  const auto expected = snapshot.first;
  cq::resume_request req{ std::move(snapshot.first) };
  return run_chat_lifecycle(connection,
                            state,
                            return_value,
                            spans,
                            options,
                            std::move(req),
                            expected,
                            &core::cluster::conversational_query_resume,
                            false,
                            "unable to resume conversational chat");
}

COUCHBASE_API
auto
conversational_query_end(connection_handle* connection,
                         const conversational_chat_resource* chat,
                         zval* return_value,
                         zval* spans,
                         const zval* options) -> core_error_info
{
  auto state = chat->state();
  auto [snap_ec, snapshot] = state->snapshot();
  if (snap_ec) {
    return { snap_ec, ERROR_LOCATION, "conversational query chat is closed" };
  }
  const auto expected = snapshot.first;
  cq::end_request req{ std::move(snapshot.first) };
  return run_chat_lifecycle(connection,
                            state,
                            return_value,
                            spans,
                            options,
                            std::move(req),
                            expected,
                            &core::cluster::conversational_query_end,
                            true,
                            "unable to end conversational chat");
}

COUCHBASE_API
auto
conversational_query_chat_handle(const conversational_chat_resource* chat, zval* return_value)
  -> core_error_info
{
  auto [ec, snapshot] = chat->state()->snapshot();
  if (ec) {
    return { ec, ERROR_LOCATION, "conversational query chat is closed" };
  }
  chat_handle_to_zval(return_value, snapshot.first);
  return {};
}

COUCHBASE_API
auto
conversational_query_handle_to_json(zval* return_value,
                                    const zend_string* chat_id,
                                    const zend_string* owner) -> core_error_info
{
  cq::chat_handle handle{};
  handle.chat_id = cb_string_new(chat_id);
  if (owner != nullptr) {
    handle.owner = cb_string_new(owner);
  }
  auto json = cq::to_json(handle);
  ZVAL_STRINGL(return_value, json.data(), json.size());
  return {};
}

COUCHBASE_API
auto
conversational_query_handle_from_json(zval* return_value, const zend_string* json)
  -> core_error_info
{
  auto [ec, handle] = cq::chat_handle_from_json(std::string_view{ ZSTR_VAL(json), ZSTR_LEN(json) });
  if (ec) {
    return { ec, ERROR_LOCATION, "invalid conversational query chat handle JSON" };
  }
  chat_handle_to_zval(return_value, handle);
  return {};
}
} // namespace couchbase::php
