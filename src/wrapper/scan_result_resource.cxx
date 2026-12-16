/**
 * Copyright 2022-Present Couchbase, Inc.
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
#include "conversion_utilities.hxx"
#include "persistent_connections_cache.hxx"
#include "scan_result_resource.hxx"

#include <core/agent_group.hxx>
#include <core/cluster.hxx>
#include <core/platform/base64.h>
#include <core/range_scan_options.hxx>
#include <core/range_scan_orchestrator.hxx>
#include <core/range_scan_orchestrator_options.hxx>
#include <core/tracing/constants.hxx>
#include <core/tracing/tracer_wrapper.hxx>
#include <core/tracing/wrapper_sdk_tracer.hxx>

#include <spdlog/fmt/bundled/core.h>

#include <array>
#include <limits>
#include <random>

namespace couchbase::php
{
namespace
{
void
populate_span_attributes(const std::shared_ptr<core::tracing::wrapper_sdk_span>& span,
                         zval* attributes)
{
  for (const auto& [key, value] : span->uint_tags()) {
    add_assoc_long(attributes, key.c_str(), static_cast<zend_long>(value));
  }
  for (const auto& [key, value] : span->string_tags()) {
    add_assoc_string(attributes, key.c_str(), value.c_str());
  }
  for (const auto& [key, value] : span->bool_tags()) {
    add_assoc_bool(attributes, key.c_str(), value);
  }
}

void
core_span_to_zval(const std::shared_ptr<core::tracing::wrapper_sdk_span>& span, zval* result)
{
  array_init(result);

  add_assoc_string(result, "name", span->name().c_str());

  zval attributes;
  array_init(&attributes);
  populate_span_attributes(span, &attributes);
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
export_scan_span(const std::shared_ptr<core::tracing::wrapper_sdk_span>& parent_span,
                 const std::shared_future<void>& spans_done,
                 zval* spans_array,
                 zval* attributes_array)
{
  bool children_ready = true;
  if (spans_done.valid()) {
    children_ready = spans_done.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
  }
  if (!parent_span) {
    return;
  }
  if (attributes_array != nullptr) {
    ZVAL_DEREF(attributes_array);
    if (Z_TYPE_P(attributes_array) == IS_ARRAY) {
      SEPARATE_ARRAY(attributes_array);
      populate_span_attributes(parent_span, attributes_array);
    }
  }
  if (children_ready && spans_array != nullptr) {
    ZVAL_DEREF(spans_array);
    if (Z_TYPE_P(spans_array) == IS_ARRAY) {
      SEPARATE_ARRAY(spans_array);
      for (const auto& child : parent_span->children()) {
        zval child_zval;
        core_span_to_zval(child, &child_zval);
        add_next_index_zval(spans_array, &child_zval);
      }
    }
  }
}
} // namespace

static int scan_result_destructor_id_{ 0 };

void
set_scan_result_destructor_id(int id)
{
  scan_result_destructor_id_ = id;
}

int
get_scan_result_destructor_id()
{
  return scan_result_destructor_id_;
}

class scan_result_resource::impl : public std::enable_shared_from_this<scan_result_resource::impl>
{
public:
  impl(connection_handle* connection,
       std::unique_ptr<couchbase::core::scan_result> scan_result,
       std::shared_ptr<couchbase::core::tracing::wrapper_sdk_span> parent_span,
       std::shared_ptr<couchbase::core::range_scan_span_tracker> span_tracker,
       std::shared_future<void> spans_done)
    : dependency_{ connection->dependency() }
    , cluster_{ connection->cluster() }
    , scan_result_{ std::move(scan_result) }
    , parent_span_{ std::move(parent_span) }
    , span_tracker_{ std::move(span_tracker) }
    , spans_done_{ std::move(spans_done) }
  {
  }

  ~impl()
  {
    if (!finished_) {
      scan_result_->cancel();
      finish_span_tracker({});
    }
  }

  impl(impl&& other) = delete;

  impl(const impl& other) = delete;

  const impl& operator=(impl&& other) = delete;

  const impl& operator=(const impl& other) = delete;

  [[nodiscard]] std::pair<std::optional<couchbase::core::range_scan_item>, core_error_info>
  next_item()
  {
    /* closing the cluster cancels the scan, which then reports range_scan_completed */
    if (auto [ec, origin] = cluster_.origin(); ec == couchbase::errc::network::cluster_closed) {
      finish_span_tracker(ec);
      return { {}, { ec, ERROR_LOCATION, "Unable to fetch scan item" } };
    }
    auto barrier = std::make_shared<
      std::promise<tl::expected<couchbase::core::range_scan_item, std::error_code>>>();
    auto f = barrier->get_future();
    scan_result_->next([barrier](couchbase::core::range_scan_item item, std::error_code ec) {
      if (ec) {
        return barrier->set_value(tl::unexpected(ec));
      }
      return barrier->set_value(std::move(item));
    });
    auto resp = f.get();
    if (!resp.has_value()) {
      if (resp.error() != couchbase::errc::key_value::range_scan_completed) {
        finish_span_tracker(resp.error());
        return { {}, { resp.error(), ERROR_LOCATION, "Unable to fetch scan item" } };
      }
      finish_span_tracker({});
      return { {}, {} };
    }
    return { resp.value(), {} };
  }

  void collect_spans(zval* spans_array, zval* attributes_array)
  {
    if (!finished_) {
      scan_result_->cancel();
      finish_span_tracker({});
    }
    export_scan_span(parent_span_, spans_done_, spans_array, attributes_array);
  }

private:
  void finish_span_tracker(std::error_code ec)
  {
    finished_ = true;
    if (span_tracker_) {
      span_tracker_->finish(ec);
    }
  }

  /* declared first, so the connection counts this object as a dependent until it is destroyed */
  std::shared_ptr<void> dependency_;
  couchbase::core::cluster cluster_;
  std::unique_ptr<couchbase::core::scan_result> scan_result_;
  std::shared_ptr<couchbase::core::tracing::wrapper_sdk_span> parent_span_;
  std::shared_ptr<couchbase::core::range_scan_span_tracker> span_tracker_;
  std::shared_future<void> spans_done_;
  bool finished_{ false };
};

COUCHBASE_API
scan_result_resource::scan_result_resource(
  connection_handle* connection,
  const couchbase::core::scan_result& scan_result,
  std::shared_ptr<couchbase::core::tracing::wrapper_sdk_span> parent_span,
  std::shared_ptr<couchbase::core::range_scan_span_tracker> span_tracker,
  std::shared_future<void> spans_done)
  : impl_{ std::make_shared<scan_result_resource::impl>(
      connection,
      std::make_unique<couchbase::core::scan_result>(scan_result),
      std::move(parent_span),
      std::move(span_tracker),
      std::move(spans_done)) }
{
}

COUCHBASE_API
void
scan_result_resource::collect_spans(zval* spans_array, zval* attributes_array)
{
  impl_->collect_spans(spans_array, attributes_array);
}

COUCHBASE_API
core_error_info
scan_result_resource::next_item(zval* return_value)
{
  auto [resp, err] = impl_->next_item();
  if (err.ec) {
    return err;
  }
  if (resp) {
    array_init(return_value);
    add_assoc_stringl(return_value, "id", resp->key.data(), resp->key.size());
    if (resp->body.has_value()) {
      auto body = resp->body.value();
      auto cas = fmt::format("{:x}", body.cas.value());
      add_assoc_stringl(return_value, "cas", cas.data(), cas.size());
      add_assoc_long(return_value, "flags", body.flags);
      add_assoc_stringl(
        return_value, "value", reinterpret_cast<const char*>(body.value.data()), body.value.size());
      add_assoc_long(return_value, "expiry", body.expiry);
      add_assoc_bool(return_value, "idsOnly", false);
    } else {
      add_assoc_bool(return_value, "idsOnly", true);
    }
  }
  return {};
}

COUCHBASE_API
std::pair<zend_resource*, core_error_info>
create_scan_result_resource(connection_handle* connection,
                            const zend_string* bucket,
                            const zend_string* scope,
                            const zend_string* collection,
                            const zval* scan_type,
                            const zval* options,
                            zval* spans_array,
                            zval* attributes_array)
{
  // Get orchestrator options
  couchbase::core::range_scan_orchestrator_options opts;

  if (auto e = cb_assign_timeout(opts, options); e.ec) {
    return { nullptr, e };
  }
  if (auto e = cb_assign_boolean(opts.ids_only, options, "idsOnly"); e.ec) {
    return { nullptr, e };
  }
  if (auto e = cb_assign_integer(opts.concurrency, options, "concurrency"); e.ec) {
    return { nullptr, e };
  }
  if (auto e = cb_assign_integer(opts.batch_byte_limit, options, "batchByteLimit"); e.ec) {
    return { nullptr, e };
  }
  if (auto e = cb_assign_integer(opts.batch_item_limit, options, "batchItemLimit"); e.ec) {
    return { nullptr, e };
  }
  if (const zval* value = zend_symtable_str_find(Z_ARRVAL_P(options), ZEND_STRL("consistentWith"));
      value != nullptr && Z_TYPE_P(value) == IS_ARRAY) {
    couchbase::core::mutation_state mutation_state{};
    const zval* item = nullptr;

    ZEND_HASH_FOREACH_VAL(Z_ARRVAL_P(value), item)
    {
      std::uint64_t partition_uuid{ 0 };
      std::uint64_t sequence_number{ 0 };
      std::uint16_t partition_id{ 0 };
      std::string bucket_name{};
      if (auto e = cb_assign_integer(partition_id, item, "partitionId"); e.ec) {
        return { nullptr, e };
      }
      if (auto e = cb_assign_integer(partition_uuid, item, "partitionUuid"); e.ec) {
        return { nullptr, e };
      }
      if (auto e = cb_assign_integer(sequence_number, item, "sequenceNumber"); e.ec) {
        return { nullptr, e };
      }
      if (auto e = cb_assign_string(bucket_name, item, "bucketName"); e.ec) {
        return { nullptr, e };
      }
      mutation_state.tokens.emplace_back(
        partition_uuid, sequence_number, partition_id, bucket_name);
    }
    ZEND_HASH_FOREACH_END();

    opts.consistent_with = mutation_state;
  }

  auto bucket_name = cb_string_new(bucket);
  auto scope_name = cb_string_new(scope);
  auto collection_name = cb_string_new(collection);

  // Get operation agent
  auto clust = connection->cluster();

  auto agent_group = couchbase::core::agent_group(clust.io_context(),
                                                  couchbase::core::agent_group_config{ { clust } });
  agent_group.open_bucket(bucket_name);
  auto agent = agent_group.get_agent(bucket_name);
  if (!agent.has_value()) {
    return { nullptr,
             { agent.error(),
               ERROR_LOCATION,
               "Cannot perform scan operation. Unable to get operation agent" } };
  }

  // Get vBucket map
  auto barrier = std::make_shared<
    std::promise<std::pair<std::error_code, std::shared_ptr<core::topology::configuration>>>>();
  auto f = barrier->get_future();
  clust.with_bucket_configuration(bucket_name, [barrier](std::error_code ec, auto config) {
    barrier->set_value({ ec, std::move(config) });
  });
  auto [ec, config] = f.get();
  if (ec) {
    return { nullptr,
             { ec, ERROR_LOCATION, "Cannot perform scan operation. Unable to get bucket config" } };
  }
  if (!config->capabilities.supports_range_scan()) {
    return { nullptr,
             { errc::common::feature_not_available,
               ERROR_LOCATION,
               "Server version does not support key-value scan operations" } };
  }
  auto vbucket_map = config->vbmap;
  if (!vbucket_map || vbucket_map->empty()) {
    return { nullptr,
             { std::error_code{},
               ERROR_LOCATION,
               "Cannot perform scan operation. Unable to get vBucket map." } };
  }

  // Create scan type

  std::variant<std::monostate,
               couchbase::core::range_scan,
               couchbase::core::prefix_scan,
               couchbase::core::sampling_scan>
    core_scan_type{};

  if (auto [e, type] = cb_get_string(scan_type, "type"); type) {
    if (type == "range_scan") {
      couchbase::core::range_scan range_scan{};
      if (const zval* from = zend_symtable_str_find(Z_ARRVAL_P(scan_type), ZEND_STRL("from"));
          from != nullptr && Z_TYPE_P(from) == IS_ARRAY) {
        couchbase::core::scan_term from_term{};
        if (auto e = cb_assign_string(from_term.term, from, "term"); e.ec) {
          return { nullptr, e };
        }
        if (auto e = cb_assign_boolean(from_term.exclusive, from, "exclusive"); e.ec) {
          return { nullptr, e };
        }
        range_scan.from = from_term;
      }
      if (const zval* to = zend_symtable_str_find(Z_ARRVAL_P(scan_type), ZEND_STRL("to"));
          to != nullptr && Z_TYPE_P(to) == IS_ARRAY) {
        couchbase::core::scan_term to_term{};
        if (auto e = cb_assign_string(to_term.term, to, "term"); e.ec) {
          return { nullptr, e };
        }
        if (auto e = cb_assign_boolean(to_term.exclusive, to, "exclusive"); e.ec) {
          return { nullptr, e };
        }
        range_scan.to = to_term;
      }
      core_scan_type = range_scan;
    } else if (type == "prefix_scan") {
      couchbase::core::prefix_scan prefix_scan{};
      if (auto e = cb_assign_string(prefix_scan.prefix, scan_type, "prefix"); e.ec) {
        return { nullptr, e };
      }
      core_scan_type = prefix_scan;
    } else if (type == "sampling_scan") {
      couchbase::core::sampling_scan sampling_scan{};
      if (auto e = cb_assign_integer(sampling_scan.limit, scan_type, "limit"); e.ec) {
        return { nullptr, e };
      }
      if (auto e = cb_assign_integer(sampling_scan.seed, scan_type, "seed"); e.ec) {
        return { nullptr, e };
      }
      if (!sampling_scan.seed.has_value()) {
        std::mt19937_64 gen{ std::random_device{}() };
        std::uniform_int_distribution<std::int64_t> dist(0,
                                                         std::numeric_limits<std::int64_t>::max());
        sampling_scan.seed = static_cast<std::uint64_t>(dist(gen));
      }
      core_scan_type = sampling_scan;
    } else {
      return { nullptr,
               { errc::common::invalid_argument, ERROR_LOCATION, "Invalid scan type provided" } };
    }
  } else if (e.ec) {
    return { nullptr, e };
  }

  std::shared_ptr<core::tracing::wrapper_sdk_span> parent_span{};
  std::shared_ptr<core::range_scan_span_tracker> span_tracker{};
  std::shared_future<void> spans_done{};
  if (connection->buffering_core_spans()) {
    parent_span = std::make_shared<core::tracing::wrapper_sdk_span>("range_scan");
    parent_span->add_bool_tag(core::tracing::attributes::range_scan::without_content,
                              opts.ids_only);
    if (const auto range = core::resolve_range(core_scan_type); range.has_value()) {
      parent_span->add_tag(core::tracing::attributes::range_scan::scan_type, "range");
      parent_span->add_tag(core::tracing::attributes::range_scan::from_term,
                           core::base64::encode(range->first.term));
      parent_span->add_tag(core::tracing::attributes::range_scan::to_term,
                           core::base64::encode(range->second.term));
    } else if (const auto* sampling = std::get_if<core::sampling_scan>(&core_scan_type);
               sampling != nullptr) {
      parent_span->add_tag(core::tracing::attributes::range_scan::scan_type, "sampling");
      parent_span->add_tag(core::tracing::attributes::range_scan::limit, sampling->limit);
      if (sampling->seed.has_value()) {
        parent_span->add_tag(core::tracing::attributes::range_scan::seed, sampling->seed.value());
      }
    }
    parent_span->add_tag(core::tracing::attributes::range_scan::num_partitions,
                         vbucket_map->size());

    auto promise = std::make_shared<std::promise<void>>();
    spans_done = promise->get_future().share();
    span_tracker = std::make_shared<core::range_scan_span_tracker>(
      [promise = std::move(promise)](std::error_code) {
        promise->set_value();
      });
    opts.parent_span = parent_span;
    opts.tracer = clust.tracer();
    opts.span_tracker = span_tracker;
  }

  auto orchestrator = couchbase::core::range_scan_orchestrator(clust.io_context(),
                                                               agent.value(),
                                                               vbucket_map.value(),
                                                               scope_name,
                                                               collection_name,
                                                               core_scan_type,
                                                               opts);

  // start scan
  auto resp = orchestrator.scan();
  if (!resp.has_value()) {
    if (span_tracker) {
      span_tracker->finish(resp.error());
    }
    export_scan_span(parent_span, spans_done, spans_array, attributes_array);
    return { nullptr, { resp.error(), ERROR_LOCATION, "Unable to start the scan" } };
  }

  auto* handle = new scan_result_resource(connection,
                                          resp.value(),
                                          std::move(parent_span),
                                          std::move(span_tracker),
                                          std::move(spans_done));

  return { zend_register_resource(handle, scan_result_destructor_id_), {} };
}

COUCHBASE_API
void
destroy_scan_result_resource(zend_resource* res)
{
  if (res->type == scan_result_destructor_id_ && res->ptr != nullptr) {
    auto* handle = static_cast<scan_result_resource*>(res->ptr);
    res->ptr = nullptr;
    destroy_in_background([handle]() {
      delete handle;
    });
  }
}
} // namespace couchbase::php
