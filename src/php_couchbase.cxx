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

#include "wrapper/common.hxx"
#include "wrapper/conversational_query_resource.hxx"
#include "wrapper/core_span_resource.hxx"
#include "wrapper/logger.hxx"
#include "wrapper/persistent_connections_cache.hxx"
#include "wrapper/scan_result_resource.hxx"
#include "wrapper/transaction_context_resource.hxx"
#include "wrapper/transactions_resource.hxx"
#include "wrapper/version.hxx"

#include "php_couchbase.hxx"

#include <couchbase/error_codes.hxx>

#include <php.h>

#include <Zend/zend_exceptions.h>
#include <ext/standard/info.h>

#include <sstream>

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_persistent_connection)
{
  couchbase::php::destroy_persistent_connection(res);
}

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_transactions)
{
  couchbase::php::destroy_transactions_resource(res);
}

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_transaction_context)
{
  couchbase::php::destroy_transaction_context_resource(res);
}

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_core_scan_result)
{
  couchbase::php::destroy_scan_result_resource(res);
}

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_core_span_resource)
{
  couchbase::php::destroy_core_span_resource(res);
}

ZEND_RSRC_DTOR_FUNC(couchbase_destroy_conversational_chat)
{
  couchbase::php::destroy_conversational_chat_resource(res);
}

PHP_RSHUTDOWN_FUNCTION(couchbase)
{
  couchbase::php::flush_logger();
  return SUCCESS;
}

/* runs after the request's variables are released, so their connections count as unused */
ZEND_MODULE_POST_ZEND_DEACTIVATE_D(couchbase)
{
  /*
   * Released transactions and scans keep their connection until their native teardown ends. The
   * wait and the expiry pass share one cutoff, so the expiry pass frees only connections the wait
   * covered.
   */
  auto cutoff = std::chrono::system_clock::now();
  couchbase::php::wait_for_teardowns_of_freeable_connections(cutoff);
  couchbase::php::sweep_detached_connections();
  couchbase::php::forget_busy_connections();
  /* a negative timeout keeps idle connections until couchbase.max_persistent needs room */
  if (COUCHBASE_G(persistent_timeout) >= 0) {
    zend_hash_apply_with_argument(
      &EG(persistent_list), couchbase::php::check_persistent_connection, &cutoff);
  }

  couchbase::php::flush_logger();
  return SUCCESS;
}

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO(ai_Exception_getContext, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_Exception___construct, 0, 0, 0)
ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, message, IS_STRING, 0, "\"\"")
ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, code, IS_LONG, 0, "0")
ZEND_ARG_OBJ_INFO_WITH_DEFAULT_VALUE(0, previous, Throwable, 1, "null")
ZEND_ARG_TYPE_INFO_WITH_DEFAULT_VALUE(0, context, IS_ARRAY, 1, "null")
ZEND_END_ARG_INFO()

PHP_METHOD(CouchbaseException, getContext)
{
  if (zend_parse_parameters_none_throw() == FAILURE) {
    return;
  }

  zval *prop, rv;
  prop =
    couchbase_read_property(couchbase::php::couchbase_exception(), getThis(), "context", 0, &rv);
  ZVAL_COPY_DEREF(return_value, prop);
}

PHP_METHOD(CouchbaseException, __construct)
{
  zend_string* message = NULL;
  zend_long code = 0;
  zval tmp, *object, *previous = NULL, *context = NULL;

  if (zend_parse_parameters(
        ZEND_NUM_ARGS(), "|SlO!a", &message, &code, &previous, zend_ce_throwable, &context) ==
      FAILURE) {
    RETURN_THROWS();
  }

  object = ZEND_THIS;

  if (message) {
    ZVAL_STR_COPY(&tmp, message);
    zend_update_property_ex(zend_ce_exception, Z_OBJ_P(object), ZSTR_KNOWN(ZEND_STR_MESSAGE), &tmp);
    zval_ptr_dtor(&tmp);
  }

  if (code) {
    ZVAL_LONG(&tmp, code);
    zend_update_property_ex(zend_ce_exception, Z_OBJ_P(object), ZSTR_KNOWN(ZEND_STR_CODE), &tmp);
  }

  if (previous) {
    zend_update_property_ex(
      zend_ce_exception, Z_OBJ_P(object), ZSTR_KNOWN(ZEND_STR_PREVIOUS), previous);
  }

  if (context) {
    zend_string* property_context_name = zend_string_init(ZEND_STRL("context"), 1);
    zend_update_property_ex(
      couchbase::php::couchbase_exception(), Z_OBJ_P(object), property_context_name, context);
    zend_string_release(property_context_name);
  }
}

/* thread-safe builds allocate the globals without running their default member initializers */
PHP_GINIT_FUNCTION(couchbase)
{
  couchbase_globals->initialized = false;
  couchbase_globals->num_persistent = 0;
}

PHP_RINIT_FUNCTION(couchbase)
{
  if (!COUCHBASE_G(initialized)) {
    couchbase::php::initialize_logger();
    COUCHBASE_G(initialized) = 1;
  }
  return SUCCESS;
}

// clang-format off
static const zend_function_entry exception_functions[] = {
        PHP_ME(CouchbaseException, getContext, ai_Exception_getContext, ZEND_ACC_PUBLIC)
        PHP_ME(CouchbaseException, __construct, ai_Exception___construct, ZEND_ACC_PUBLIC)
        PHP_FE_END
};

PHP_INI_BEGIN()
STD_PHP_INI_ENTRY("couchbase.max_persistent", "-1", PHP_INI_SYSTEM, OnUpdateLong, max_persistent, zend_couchbase_globals, couchbase_globals)
STD_PHP_INI_ENTRY("couchbase.persistent_timeout", "-1", PHP_INI_SYSTEM, OnUpdateLong, persistent_timeout, zend_couchbase_globals, couchbase_globals)
STD_PHP_INI_ENTRY("couchbase.log_level", nullptr, PHP_INI_ALL, OnUpdateString, log_level, zend_couchbase_globals, couchbase_globals)
/* use php_error() for logging */
STD_PHP_INI_ENTRY("couchbase.log_php_log_err", "1", PHP_INI_SYSTEM, OnUpdateBool, log_php_log_err, zend_couchbase_globals, couchbase_globals)
STD_PHP_INI_ENTRY("couchbase.log_stderr", "0", PHP_INI_SYSTEM, OnUpdateBool, log_stderr, zend_couchbase_globals, couchbase_globals)
/* write logs to given file (does not override couchbase.log_use_php_error) */
STD_PHP_INI_ENTRY("couchbase.log_path", "", PHP_INI_SYSTEM, OnUpdateString, log_path, zend_couchbase_globals, couchbase_globals)
/* enables the functions the test suite uses to force races; never set in production */
STD_PHP_INI_ENTRY("couchbase.test_hooks", "0", PHP_INI_SYSTEM, OnUpdateBool, test_hooks, zend_couchbase_globals, couchbase_globals)
PHP_INI_END()
// clang-format on

PHP_MINIT_FUNCTION(couchbase)
{
  (void)type;
  REGISTER_INI_ENTRIES();

  couchbase::php::initialize_exceptions(exception_functions);
  couchbase::php::register_logger_fork_handlers();

  couchbase::php::set_persistent_connection_destructor_id(
    zend_register_list_destructors_ex(nullptr,
                                      couchbase_destroy_persistent_connection,
                                      "couchbase_persistent_connection",
                                      module_number));
  couchbase::php::set_transactions_destructor_id(zend_register_list_destructors_ex(
    couchbase_destroy_transactions, nullptr, "couchbase_transactions", module_number));
  couchbase::php::set_transaction_context_destructor_id(
    zend_register_list_destructors_ex(couchbase_destroy_transaction_context,
                                      nullptr,
                                      "couchbase_transaction_context",
                                      module_number));
  couchbase::php::set_scan_result_destructor_id(zend_register_list_destructors_ex(
    couchbase_destroy_core_scan_result, nullptr, "couchbase_scan_result", module_number));

  couchbase::php::set_core_span_destructor_id(zend_register_list_destructors_ex(
    couchbase::php::destroy_core_span_resource, nullptr, "couchbase_core_span", module_number));

  couchbase::php::set_conversational_chat_destructor_id(
    zend_register_list_destructors_ex(couchbase_destroy_conversational_chat,
                                      nullptr,
                                      "couchbase_conversational_chat",
                                      module_number));

  return SUCCESS;
}

struct logger_flusher {
  logger_flusher() = default;
  ~logger_flusher()
  {
    couchbase::php::flush_logger();
  }
};

static void
couchbase_throw_exception(const couchbase::php::core_error_info& error_info)
{
  if (!error_info.ec) {
    return; // success
  }

  zval ex;
  couchbase::php::create_exception(&ex, error_info);
  zend_throw_exception_object(&ex);
}

namespace
{
PHP_MSHUTDOWN_FUNCTION(couchbase)
{
  couchbase::php::shutdown_logger();
  couchbase::php::unregister_logger_fork_handlers();

  (void)type;
  (void)module_number;
  return SUCCESS;
}

PHP_FUNCTION(version)
{
  if (zend_parse_parameters_none_throw() == FAILURE) {
    RETURN_NULL();
  }
  couchbase::php::core_version(return_value);
}

PHP_FUNCTION(notifyFork)
{
  zend_string* fork_event = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_STR(fork_event)
  ZEND_PARSE_PARAMETERS_END();

  if (auto e = couchbase::php::notify_fork(fork_event); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }

  RETURN_NULL();
}

PHP_FUNCTION(holdLogSinkForTest)
{
  zend_long milliseconds = 0;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_LONG(milliseconds)
  ZEND_PARSE_PARAMETERS_END();

  if (!COUCHBASE_G(test_hooks)) {
    zend_throw_error(nullptr, "holdLogSinkForTest() requires couchbase.test_hooks=1");
    RETURN_THROWS();
  }
  if (milliseconds < 1 || milliseconds > 10'000) {
    zend_argument_value_error(1, "must be between 1 and 10000");
    RETURN_THROWS();
  }
#ifdef _WIN32
  zend_throw_error(nullptr, "holdLogSinkForTest() is not available on Windows");
  RETURN_THROWS();
#else
  couchbase::php::hold_log_sink_for_test(std::chrono::milliseconds(milliseconds));
  RETURN_NULL();
#endif
}

PHP_FUNCTION(allowEnterpriseAnalytics)
{
  couchbase::php::allow_enterprise_analytics();
  RETURN_NULL();
}

PHP_FUNCTION(createConnection)
{
  zend_string* connection_hash = nullptr;
  zend_string* connection_string = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 3)
  Z_PARAM_STR(connection_hash)
  Z_PARAM_STR(connection_string)
  Z_PARAM_ARRAY(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto [resource, e] =
    couchbase::php::create_persistent_connection(connection_hash, connection_string, options);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }

  RETURN_RES(resource);
}

PHP_FUNCTION(closeConnection)
{
  zval* connection = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(connection)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  if (Z_RES_P(connection)->type == couchbase::php::get_persistent_connection_destructor_id()) {
    couchbase::php::close_persistent_connection(Z_RES_P(connection));
  }
  RETURN_NULL();
}

inline auto
fetch_couchbase_connection_from_resource(zval* resource) -> couchbase::php::connection_handle*
{
  auto* handle = static_cast<couchbase::php::connection_handle*>(
    zend_fetch_resource(Z_RES_P(resource),
                        "couchbase_persistent_connection",
                        couchbase::php::get_persistent_connection_destructor_id()));
  if (handle != nullptr && handle->closed()) {
    couchbase_throw_exception({ couchbase::errc::network::cluster_closed,
                                ERROR_LOCATION,
                                "the connection has been closed by Cluster::disconnect()" });
    return nullptr;
  }
  return handle;
}

PHP_FUNCTION(clusterVersion)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  auto version = handle->cluster_version(name);
  if (version.empty()) {
    RETURN_NULL();
  }
  RETURN_STRINGL(version.data(), version.size());
}

PHP_FUNCTION(clusterLabels)
{
  zval* connection = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(connection)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  handle->cluster_labels(return_value);
}

PHP_FUNCTION(replicasConfiguredForBucket)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (handle->replicas_configured_for_bucket(name)) {
    RETURN_TRUE;
  }
  RETURN_FALSE;
}

PHP_FUNCTION(openBucket)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->bucket_open(name); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(closeBucket)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->bucket_close(name); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(authenticatorSet)
{
  zval* connection = nullptr;
  zval* authenticator = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(authenticator)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->authenticator_set(authenticator); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  /* sockets opened before the change stay authenticated with the previous credentials */
  couchbase::php::detach_persistent_connection(Z_RES_P(connection));
}

PHP_FUNCTION(documentUpsert)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zend_long flags = 0;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(7, 9)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(value)
  Z_PARAM_LONG(flags)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_upsert(
        return_value, spans, bucket, scope, collection, id, value, flags, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentInsert)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zend_long flags = 0;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(7, 9)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(value)
  Z_PARAM_LONG(flags)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_insert(
        return_value, spans, bucket, scope, collection, id, value, flags, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentReplace)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zend_long flags = 0;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(7, 9)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(value)
  Z_PARAM_LONG(flags)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_replace(
        return_value, spans, bucket, scope, collection, id, value, flags, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentAppend)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope) Z_PARAM_STR(collection) Z_PARAM_STR(id) Z_PARAM_STR(value)
    Z_PARAM_OPTIONAL Z_PARAM_ARRAY_OR_NULL(options) Z_PARAM_ZVAL_OR_NULL(spans)
      ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_append(return_value, spans, bucket, scope, collection, id, value, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentPrepend)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(value)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_prepend(
        return_value, spans, bucket, scope, collection, id, value, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentIncrement)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_increment(return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentDecrement)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_decrement(return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGet)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get(return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGetAnyReplica)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_any_replica(
        return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGetAllReplicas)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_all_replicas(
        return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGetReplica)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* strategy = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_ARRAY(strategy)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_replica(
        return_value, spans, bucket, scope, collection, id, strategy, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGetAndLock)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_long lock_time;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_LONG(lock_time)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_and_lock(
        return_value, spans, bucket, scope, collection, id, lock_time, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentUnlock)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* cas = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(cas)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_unlock(return_value, spans, bucket, scope, collection, id, cas, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentRemove)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_remove(return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentGetAndTouch)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_long expiry;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_LONG(expiry)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_and_touch(
        return_value, spans, bucket, scope, collection, id, expiry, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentTouch)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_long expiry;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_LONG(expiry)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_touch(return_value, spans, bucket, scope, collection, id, expiry, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentExists)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_exists(return_value, spans, bucket, scope, collection, id, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentMutateIn)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* specs = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_ARRAY(specs)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_mutate_in(
        return_value, spans, bucket, scope, collection, id, specs, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentLookupIn)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* specs = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_ARRAY(specs)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_lookup_in(
        return_value, spans, bucket, scope, collection, id, specs, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentLookupInAnyReplica)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* specs = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_ARRAY(specs)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_lookup_in_any_replica(
        return_value, spans, bucket, scope, collection, id, specs, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentLookupInAllReplicas)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zval* specs = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_ARRAY(specs)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_lookup_in_all_replicas(
        return_value, spans, bucket, scope, collection, id, specs, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

static inline couchbase::php::scan_result_resource*
fetch_couchbase_scan_result_from_resource(zval* resource)
{
  return static_cast<couchbase::php::scan_result_resource*>(zend_fetch_resource(
    Z_RES_P(resource), "couchbase_scan_result", couchbase::php::get_scan_result_destructor_id()));
}

PHP_FUNCTION(createDocumentScanResult)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zval* scan_type = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;
  zval* attributes = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_ARRAY(scan_type)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL(spans)
  Z_PARAM_ZVAL(attributes)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  auto [resource, e] = couchbase::php::create_scan_result_resource(
    handle, bucket, scope, collection, scan_type, options, spans, attributes);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_RES(resource);
}

PHP_FUNCTION(documentScanNextItem)
{
  zval* scan_result = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(scan_result)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* scan_res = fetch_couchbase_scan_result_from_resource(scan_result);
  if (scan_res == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = scan_res->next_item(return_value); e.ec) {

    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentScanCollectSpans)
{
  zval* scan_result = nullptr;
  zval* spans = nullptr;
  zval* attributes = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 3)
  Z_PARAM_RESOURCE(scan_result)
  Z_PARAM_ZVAL(spans)
  Z_PARAM_ZVAL(attributes)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* scan_res = fetch_couchbase_scan_result_from_resource(scan_result);
  if (scan_res == nullptr) {
    RETURN_THROWS();
  }
  scan_res->collect_spans(spans, attributes);
}

PHP_FUNCTION(documentGetMulti)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zval* ids = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_ARRAY(ids)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->document_get_multi(return_value, bucket, scope, collection, ids, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentRemoveMulti)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zval* entries = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_ARRAY(entries)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_remove_multi(return_value, bucket, scope, collection, entries, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(documentUpsertMulti)
{
  zval* connection = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zval* entries = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_ARRAY(entries)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->document_upsert_multi(return_value, bucket, scope, collection, entries, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(query)
{
  zval* connection = nullptr;
  zend_string* statement = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(statement)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query(return_value, spans, statement, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsQuery)
{
  zval* connection = nullptr;
  zend_string* statement = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(statement)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->analytics_query(return_value, spans, statement, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(viewQuery)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* design_document_name = nullptr;
  zend_string* view_name = nullptr;
  zend_long name_space = 0;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(design_document_name)
  Z_PARAM_STR(view_name)
  Z_PARAM_LONG(name_space)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->view_query(
        return_value, spans, bucket_name, design_document_name, view_name, name_space, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchQuery)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zend_string* query = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_STR(query)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->search_query(return_value, spans, index_name, query, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(vectorSearch)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zend_string* query = nullptr;
  zend_string* vector_search = nullptr;
  zval* options = nullptr;
  zval* vector_options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_STR(query)
  Z_PARAM_STR(vector_search)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ARRAY_OR_NULL(vector_options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->search(
        return_value, spans, index_name, query, options, vector_search, vector_options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(ping)
{
  zval* connection = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->ping(return_value, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(diagnostics)
{
  zval* connection = nullptr;
  zend_string* reportId = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(reportId)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->diagnostics(return_value, reportId, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(waitUntilReady)
{
  zval* connection = nullptr;
  zend_long timeoutMilliseconds = 0;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_LONG(timeoutMilliseconds)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->wait_until_ready(timeoutMilliseconds, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexGet)
{
  zval* connection = nullptr;
  zend_string* index_name;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->search_index_get(return_value, spans, index_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->search_index_get_all(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexUpsert)
{
  zval* connection = nullptr;
  zval* index = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(index)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_upsert(return_value, spans, index, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexDrop)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_drop(return_value, spans, index_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexGetDocumentsCount)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_get_documents_count(return_value, spans, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexIngestPause)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_control_ingest(return_value, spans, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexIngestResume)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_control_ingest(return_value, spans, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexQueryingAllow)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_control_query(return_value, spans, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexQueryingDisallow)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->search_index_control_query(return_value, spans, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexPlanFreeze)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->search_index_control_plan_freeze(return_value, spans, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexPlanUnfreeze)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->search_index_control_plan_freeze(return_value, spans, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(searchIndexDocumentAnalyze)
{
  zval* connection = nullptr;
  zend_string* index_name = nullptr;
  zend_string* document = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(index_name)
  Z_PARAM_STR(document)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e =
        handle->search_index_analyze_document(return_value, spans, index_name, document, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexGet)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->scope_search_index_get(
        return_value, spans, bucket_name, scope_name, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexGetAll)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e =
        handle->scope_search_index_get_all(return_value, spans, bucket_name, scope_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexUpsert)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zval* index = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_ARRAY(index)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_upsert(
        return_value, spans, bucket_name, scope_name, index, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexDrop)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_drop(
        return_value, spans, bucket_name, scope_name, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexGetDocumentsCount)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_get_documents_count(
        return_value, spans, bucket_name, scope_name, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexIngestPause)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_ingest(
        return_value, spans, bucket_name, scope_name, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexIngestResume)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_ingest(
        return_value, spans, bucket_name, scope_name, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexQueryingAllow)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_query(
        return_value, spans, bucket_name, scope_name, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexQueryingDisallow)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_query(
        return_value, spans, bucket_name, scope_name, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexPlanFreeze)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_plan_freeze(
        return_value, spans, bucket_name, scope_name, index_name, true, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexPlanUnfreeze)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_control_plan_freeze(
        return_value, spans, bucket_name, scope_name, index_name, false, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeSearchIndexDocumentAnalyze)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* index_name = nullptr;
  zend_string* document = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_STR(document)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options);
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_search_index_analyze_document(
        return_value, spans, bucket_name, scope_name, index_name, document, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(viewIndexUpsert)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zval* index = nullptr;
  zend_long name_space = 0;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_ARRAY(index)
  Z_PARAM_LONG(name_space)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e =
        handle->view_index_upsert(return_value, spans, bucket_name, index, name_space, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketCreate)
{
  zval* connection = nullptr;
  zval* bucket_settings = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(bucket_settings)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_create(return_value, spans, bucket_settings, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketGet)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_get(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_get_all(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketDrop)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_drop(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketFlush)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_flush(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(bucketUpdate)
{
  zval* connection = nullptr;
  zval* bucket_settings = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(bucket_settings)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->bucket_update(return_value, spans, bucket_settings, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeGetAll)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_get_all(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeCreate)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_create(return_value, spans, bucket_name, scope_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(scopeDrop)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->scope_drop(return_value, spans, bucket_name, scope_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(collectionCreate)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* settings = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(settings)
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->collection_create(
        return_value, spans, bucket_name, scope_name, collection_name, settings, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(collectionDrop)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->collection_drop(
        return_value, spans, bucket_name, scope_name, collection_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(collectionUpdate)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* settings = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_ARRAY(settings)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  if (auto e = handle->collection_update(
        return_value, spans, bucket_name, scope_name, collection_name, settings, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

static inline couchbase::php::transactions_resource*
fetch_couchbase_transactions_from_resource(zval* resource)
{
  return static_cast<couchbase::php::transactions_resource*>(zend_fetch_resource(
    Z_RES_P(resource), "couchbase_transactions", couchbase::php::get_transactions_destructor_id()));
}

PHP_FUNCTION(createTransactions)
{
  zval* connection = nullptr;
  zval* configuration = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 2)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(configuration)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto [resource, e] = couchbase::php::create_transactions_resource(handle, configuration);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_RES(resource);
}

static inline couchbase::php::transaction_context_resource*
fetch_couchbase_transaction_context_from_resource(zval* resource)
{
  auto* context = static_cast<couchbase::php::transaction_context_resource*>(
    zend_fetch_resource(Z_RES_P(resource),
                        "couchbase_transaction_context",
                        couchbase::php::get_transaction_context_destructor_id()));
  /* a closed cluster stops its io_context, so work posted to it would never complete */
  if (context != nullptr && context->closed()) {
    couchbase_throw_exception({ couchbase::errc::network::cluster_closed,
                                ERROR_LOCATION,
                                "the connection has been closed by Cluster::disconnect()" });
    return nullptr;
  }
  return context;
}

PHP_FUNCTION(createTransactionContext)
{
  zval* transactions = nullptr;
  zval* configuration = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 2)
  Z_PARAM_RESOURCE(transactions)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(configuration)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_transactions_from_resource(transactions);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto [resource, e] = couchbase::php::create_transaction_context_resource(handle, configuration);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_RES(resource);
}

PHP_FUNCTION(transactionNewAttempt)
{
  zval* transaction = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(transaction)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->new_attempt(); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(transactionCommit)
{
  zval* transaction = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(transaction)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->commit(return_value); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionRollback)
{
  zval* transaction = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(transaction)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->rollback(); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(transactionGet)
{
  zval* transaction = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 5)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->get(return_value, bucket, scope, collection, id); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionGetReplicaFromPreferredServerGroup)
{
  zval* transaction = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 5)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->get_replica_from_preferred_server_group(
        return_value, bucket, scope, collection, id);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionGetMulti)
{
  zval* transaction = nullptr;
  zval* entries = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_ARRAY(entries)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->get_multi(return_value, entries, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionGetMultiReplicasFromPreferredServerGroup)
{
  zval* transaction = nullptr;
  zval* entries = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_ARRAY(entries)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->get_multi_replicas_from_preferred_server_group(return_value, entries, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionInsert)
{
  zval* transaction = nullptr;
  zend_string* bucket = nullptr;
  zend_string* scope = nullptr;
  zend_string* collection = nullptr;
  zend_string* id = nullptr;
  zend_string* value = nullptr;
  zend_long flags = 0;

  ZEND_PARSE_PARAMETERS_START(7, 7)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_STR(bucket)
  Z_PARAM_STR(scope)
  Z_PARAM_STR(collection)
  Z_PARAM_STR(id)
  Z_PARAM_STR(value)
  Z_PARAM_LONG(flags)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->insert(return_value, bucket, scope, collection, id, value, flags); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionReplace)
{
  zval* transaction = nullptr;
  zval* document = nullptr;
  zend_string* value = nullptr;
  zend_long flags = 0;


  ZEND_PARSE_PARAMETERS_START(4, 4)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_ARRAY(document)
  Z_PARAM_STR(value)
  Z_PARAM_LONG(flags)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->replace(return_value, document, value, flags); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionRemove)
{
  zval* transaction = nullptr;
  zval* document = nullptr;
  zend_string* value = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 2)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_ARRAY(document)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->remove(document); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(transactionQuery)
{
  zval* transaction = nullptr;
  zend_string* statement = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(transaction)
  Z_PARAM_STR(statement)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* context = fetch_couchbase_transaction_context_from_resource(transaction);
  if (context == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = context->query(return_value, statement, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(userUpsert)
{
  zval* connection = nullptr;
  zval* user = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(user)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->user_upsert(return_value, spans, user, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(userGet)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->user_get(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(userGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->user_get_all(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(userDrop)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->user_drop(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(passwordChange)
{
  zval* connection = nullptr;
  zend_string* new_password = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(new_password)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->change_password(return_value, spans, new_password, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(groupUpsert)
{
  zval* connection = nullptr;
  zval* group = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(group)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->group_upsert(return_value, spans, group, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(groupGet)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->group_get(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(groupGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->group_get_all(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(groupDrop)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->group_drop(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(roleGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->role_get_all(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(queryIndexGetAll)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_get_all(return_value, spans, bucket_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(queryIndexCreate)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* index_name = nullptr;
  zval* keys = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_ARRAY(keys)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_create(spans, bucket_name, index_name, keys, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(queryIndexCreatePrimary)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_create_primary(spans, bucket_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(queryIndexDrop)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_drop(spans, bucket_name, index_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(queryIndexDropPrimary)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_drop_primary(spans, bucket_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(queryIndexBuildDeferred)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->query_index_build_deferred(return_value, spans, bucket_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(collectionQueryIndexGetAll)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_get_all(
        return_value, spans, bucket_name, scope_name, collection_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(collectionQueryIndexCreate)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zend_string* index_name = nullptr;
  zval* keys = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(6, 8)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_ARRAY(keys)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_create(
        spans, bucket_name, scope_name, collection_name, index_name, keys, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(collectionQueryIndexCreatePrimary)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_create_primary(
        spans, bucket_name, scope_name, collection_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(collectionQueryIndexDrop)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(5, 7)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_drop(
        spans, bucket_name, scope_name, collection_name, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(collectionQueryIndexDropPrimary)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_drop_primary(
        spans, bucket_name, scope_name, collection_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_NULL();
}

PHP_FUNCTION(collectionQueryIndexBuildDeferred)
{
  zval* connection = nullptr;
  zend_string* bucket_name = nullptr;
  zend_string* scope_name = nullptr;
  zend_string* collection_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_STR(scope_name)
  Z_PARAM_STR(collection_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->collection_query_index_build_deferred(
        return_value, spans, bucket_name, scope_name, collection_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsDataverseCreate)
{
  zval* connection = nullptr;
  zend_string* dataverse_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataverse_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_create_dataverse(return_value, spans, dataverse_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsDataverseDrop)
{
  zval* connection = nullptr;
  zend_string* dataverse_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataverse_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_drop_dataverse(return_value, spans, dataverse_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsDatasetCreate)
{
  zval* connection = nullptr;
  zend_string* dataset_name = nullptr;
  zend_string* bucket_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataset_name)
  Z_PARAM_STR(bucket_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e =
        handle->analytics_create_dataset(return_value, spans, dataset_name, bucket_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsDatasetDrop)
{
  zval* connection = nullptr;
  zend_string* dataset_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataset_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_drop_dataset(return_value, spans, dataset_name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsDatasetGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_get_all_datasets(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsIndexCreate)
{
  zval* connection = nullptr;
  zend_string* dataset_name = nullptr;
  zend_string* index_name = nullptr;
  zval* fields = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(4, 6)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataset_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_ARRAY(fields)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_create_index(
        return_value, spans, dataset_name, index_name, fields, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsIndexDrop)
{
  zval* connection = nullptr;
  zend_string* dataset_name = nullptr;
  zend_string* index_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(dataset_name)
  Z_PARAM_STR(index_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_drop_index(return_value, spans, dataset_name, index_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsIndexGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_get_all_indexes(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkConnect)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_connect_link(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkDisconnect)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_disconnect_link(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsPendingMutationsGet)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_get_pending_mutations(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkCreate)
{
  zval* connection = nullptr;
  zval* analytics_link = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(analytics_link)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_create_link(return_value, spans, analytics_link, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkReplace)
{
  zval* connection = nullptr;
  zval* analytics_link = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(analytics_link)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_replace_link(return_value, spans, analytics_link, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkDrop)
{
  zval* connection = nullptr;
  zend_string* link_name = nullptr;
  zend_string* dataverse_name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(link_name)
  Z_PARAM_STR(dataverse_name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_drop_link(return_value, spans, link_name, dataverse_name, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(analyticsLinkGetAll)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->analytics_get_all_links(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingUpsertFunction)
{
  zval* connection = nullptr;
  zval* function = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(function)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_upsert_function(return_value, spans, function, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingDropFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_drop_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingDeployFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_deploy_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingUndeployFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_undeploy_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingPauseFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_pause_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingResumeFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_resume_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingGetFunction)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_get_function(return_value, spans, name, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingGetAllFunctions)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_get_all_functions(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(eventingGetStatus)
{
  zval* connection = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = handle->eventing_get_status(return_value, spans, options); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

static inline couchbase::php::core_span_resource*
fetch_couchbase_core_span_from_resource(zval* resource)
{
  return static_cast<couchbase::php::core_span_resource*>(zend_fetch_resource(
    Z_RES_P(resource), "couchbase_core_span", couchbase::php::get_core_span_destructor_id()));
}

PHP_FUNCTION(coreSpanCreate)
{
  zval* connection = nullptr;
  zend_string* name = nullptr;
  zval* parent_span = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(name)
  Z_PARAM_OPTIONAL
  Z_PARAM_RESOURCE_OR_NULL(parent_span)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  couchbase::php::connection_handle* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  couchbase::php::core_span_resource* parent_span_resource = nullptr;
  if (parent_span != nullptr) {
    parent_span_resource = fetch_couchbase_core_span_from_resource(parent_span);
  }

  auto core_span_resource =
    couchbase::php::create_core_span_resource(handle, name, parent_span_resource);

  RETURN_RES(core_span_resource);
}

PHP_FUNCTION(coreSpanEnd)
{
  zval* span = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(span)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* span_resource = fetch_couchbase_core_span_from_resource(span);
  if (span_resource == nullptr) {
    RETURN_THROWS();
  }

  span_resource->end();
}

PHP_FUNCTION(coreSpanAddTag)
{
  zval* span = nullptr;
  zend_string* key = nullptr;
  zval* value = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 3)
  Z_PARAM_RESOURCE(span)
  Z_PARAM_STR(key)
  Z_PARAM_ZVAL(value)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* span_resource = fetch_couchbase_core_span_from_resource(span);
  if (span_resource == nullptr) {
    RETURN_THROWS();
  }

  span_resource->add_tag(key, value);
}

PHP_FUNCTION(coreMeterRecordOperationDuration)
{
  zval* connection = nullptr;
  zend_long value = 0;
  zval* tags = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 3)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_LONG(value)
  Z_PARAM_ARRAY(tags)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  couchbase::php::connection_handle* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }

  handle->record_core_meter_operation_duration(value, tags);
}

static inline couchbase::php::conversational_chat_resource*
fetch_couchbase_conversational_chat_from_resource(zval* resource)
{
  return static_cast<couchbase::php::conversational_chat_resource*>(
    zend_fetch_resource(Z_RES_P(resource),
                        "couchbase_conversational_chat",
                        couchbase::php::get_conversational_chat_destructor_id()));
}

PHP_FUNCTION(conversationalQuery)
{
  zval* connection = nullptr;
  zend_string* prompt = nullptr;
  zval* keyspaces = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_STR(prompt)
  Z_PARAM_ARRAY(keyspaces)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = couchbase::php::conversational_query(
        handle, return_value, spans, prompt, keyspaces, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryBeginChat)
{
  zval* connection = nullptr;
  zval* keyspaces = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_ARRAY(keyspaces)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto [res, e] =
    couchbase::php::conversational_query_begin_chat(handle, spans, keyspaces, options);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_RES(res);
}

PHP_FUNCTION(conversationalQueryAttachChat)
{
  zval* chat_handle = nullptr;
  zval* options = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 2)
  Z_PARAM_ARRAY(chat_handle)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto [res, e] = couchbase::php::conversational_query_attach_chat(chat_handle, options);
  if (e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
  RETURN_RES(res);
}

PHP_FUNCTION(conversationalQueryAsk)
{
  zval* connection = nullptr;
  zval* chat_state = nullptr;
  zend_string* prompt = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(3, 5)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_RESOURCE(chat_state)
  Z_PARAM_STR(prompt)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto* chat = fetch_couchbase_conversational_chat_from_resource(chat_state);
  if (chat == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = couchbase::php::conversational_query_ask(
        handle, chat, return_value, spans, prompt, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryPause)
{
  zval* connection = nullptr;
  zval* chat_state = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_RESOURCE(chat_state)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto* chat = fetch_couchbase_conversational_chat_from_resource(chat_state);
  if (chat == nullptr) {
    RETURN_THROWS();
  }
  if (auto e =
        couchbase::php::conversational_query_pause(handle, chat, return_value, spans, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryResume)
{
  zval* connection = nullptr;
  zval* chat_state = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_RESOURCE(chat_state)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto* chat = fetch_couchbase_conversational_chat_from_resource(chat_state);
  if (chat == nullptr) {
    RETURN_THROWS();
  }
  if (auto e =
        couchbase::php::conversational_query_resume(handle, chat, return_value, spans, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryEnd)
{
  zval* connection = nullptr;
  zval* chat_state = nullptr;
  zval* options = nullptr;
  zval* spans = nullptr;

  ZEND_PARSE_PARAMETERS_START(2, 4)
  Z_PARAM_RESOURCE(connection)
  Z_PARAM_RESOURCE(chat_state)
  Z_PARAM_OPTIONAL
  Z_PARAM_ARRAY_OR_NULL(options)
  Z_PARAM_ZVAL_OR_NULL(spans)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* handle = fetch_couchbase_connection_from_resource(connection);
  if (handle == nullptr) {
    RETURN_THROWS();
  }
  auto* chat = fetch_couchbase_conversational_chat_from_resource(chat_state);
  if (chat == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = couchbase::php::conversational_query_end(handle, chat, return_value, spans, options);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryChatHandle)
{
  zval* chat_state = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_RESOURCE(chat_state)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  auto* chat = fetch_couchbase_conversational_chat_from_resource(chat_state);
  if (chat == nullptr) {
    RETURN_THROWS();
  }
  if (auto e = couchbase::php::conversational_query_chat_handle(chat, return_value); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryHandleToJson)
{
  zend_string* chat_id = nullptr;
  zend_string* owner = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 2)
  Z_PARAM_STR(chat_id)
  Z_PARAM_OPTIONAL
  Z_PARAM_STR_OR_NULL(owner)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  if (auto e = couchbase::php::conversational_query_handle_to_json(return_value, chat_id, owner);
      e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

PHP_FUNCTION(conversationalQueryHandleFromJson)
{
  zend_string* json = nullptr;

  ZEND_PARSE_PARAMETERS_START(1, 1)
  Z_PARAM_STR(json)
  ZEND_PARSE_PARAMETERS_END();

  logger_flusher guard;

  if (auto e = couchbase::php::conversational_query_handle_from_json(return_value, json); e.ec) {
    couchbase_throw_exception(e);
    RETURN_THROWS();
  }
}

static PHP_MINFO_FUNCTION(couchbase)
{
  php_info_print_table_start();
  php_info_print_table_row(2, "couchbase", "enabled");
  php_info_print_table_row(2, "couchbase_extension_version", PHP_COUCHBASE_VERSION);
  php_info_print_table_row(2, "couchbase_extension_revision", couchbase::php::extension_revision());
  php_info_print_table_row(2, "couchbase_client_revision", couchbase::php::cxx_client_revision());
  php_info_print_table_row(
    2, "couchbase_persistent_connections", std::to_string(COUCHBASE_G(num_persistent)).c_str());
  php_info_print_table_end();
  DISPLAY_INI_ENTRIES();
}
} // namespace

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_version, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_notifyFork, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, forkEvent, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_holdLogSinkForTest, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, milliseconds, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_allowEnterpriseAnalytics, 0, 0, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_clusterVersion, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_clusterLabels, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_replicasConfiguredForBucket, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_createConnection, 0, 0, 3)
ZEND_ARG_TYPE_INFO(0, connectionHash, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, connectionString, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_closeConnection, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_openBucket, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_closeBucket, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_authenticatorSet, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, authenticator, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentUpsert, 0, 0, 7)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentInsert, 0, 0, 7)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentReplace, 0, 0, 7)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentAppend, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentPrepend, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentIncrement, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentDecrement, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGet, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetAnyReplica, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetAllReplicas, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetReplica, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, strategy, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetAndLock, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, lockTimeSeconds, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetAndTouch, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, expirySeconds, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentUnlock, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, cas, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentRemove, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentTouch, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, expirySeconds, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentExists, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentMutateIn, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, specs, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentLookupIn, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, specs, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentLookupInAnyReplica, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, specs, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentLookupInAllReplicas, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, specs, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_CouchbaseExtension_createDocumentScanResult,
                                        0,
                                        5,
                                        IS_MIXED,
                                        1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scan_type, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, attributes, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentScanNextItem, 0, 0, 1)
ZEND_ARG_INFO(0, scan_result)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentScanCollectSpans, 0, 0, 3)
ZEND_ARG_INFO(0, scan_result)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, attributes, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentGetMulti, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, ids, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentRemoveMulti, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, entries, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_documentUpsertMulti, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucket, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scope, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collection, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, entries, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_query, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, statement, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsQuery, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, statement, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_viewQuery, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, designDocumentName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, viewName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, nameSpace, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchQuery, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, query, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_vectorSearch, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, query, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, vector_search, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(0, vector_options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_ping, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_diagnostics, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, reportId, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_waitUntilReady, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, timeoutMilliseconds, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexGet, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexUpsert, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, index, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexGetDocumentsCount, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexIngestPause, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexIngestResume, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexQueryingAllow, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexQueryingDisallow, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexPlanFreeze, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexPlanUnfreeze, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_searchIndexDocumentAnalyze, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, document, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexGet, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexGetAll, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexUpsert, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, index, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexDrop, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexGetDocumentsCount, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexIngestPause, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexIngestResume, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexQueryingAllow, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexQueryingDisallow, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexPlanFreeze, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexPlanUnfreeze, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeSearchIndexDocumentAnalyze, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, document, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_viewIndexUpsert, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, index, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, nameSpace, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketCreate, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketSettings, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketUpdate, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketSettings, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketGet, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_bucketFlush, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeGetAll, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeCreate, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_scopeDrop, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionCreate, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, settings, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionDrop, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionUpdate, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, settings, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_CouchbaseExtension_createTransactions, 0, 0, IS_MIXED, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, configuration, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_WITH_RETURN_TYPE_INFO_EX(ai_CouchbaseExtension_createTransactionContext,
                                        0,
                                        0,
                                        IS_MIXED,
                                        1)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, configuration, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionNewAttempt, 0, 0, 1)
ZEND_ARG_INFO(0, transactions)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionCommit, 0, 0, 1)
ZEND_ARG_INFO(0, transactions)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionRollback, 0, 0, 1)
ZEND_ARG_INFO(0, transactions)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionGet, 0, 0, 5)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionGetReplicaFromPreferredServerGroup, 0, 0, 5)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionGetMulti, 0, 0, 2)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, entries, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionGetMultiReplicasFromPreferredServerGroup,
                       0,
                       0,
                       2)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, entries, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionInsert, 0, 0, 7)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, id, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionReplace, 0, 0, 4)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, document, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, flags, IS_LONG, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionRemove, 0, 0, 2)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, document, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_transactionQuery, 0, 0, 2)
ZEND_ARG_INFO(0, transactions)
ZEND_ARG_TYPE_INFO(0, statement, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_userUpsert, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, user, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_userGet, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_userGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_userDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_passwordChange, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, new_password, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_groupUpsert, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, group, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_groupGet, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_groupGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_groupDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_roleGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexGetAll, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexCreate, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, fields, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexCreatePrimary, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexDrop, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexDropPrimary, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_queryIndexBuildDeferred, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexGetAll, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexCreate, 0, 0, 6)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, fields, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexCreatePrimary, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexDrop, 0, 0, 5)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexDropPrimary, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_collectionQueryIndexBuildDeferred, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, scopeName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, collectionName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsDataverseCreate, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, dataverseName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsDataverseDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, dataverseName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsDatasetCreate, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, datasetName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, bucketName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsDatasetDrop, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, datasetName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsDatasetGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsIndexCreate, 0, 0, 4)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, datasetName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, fields, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsIndexDrop, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, datasetName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, indexName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsIndexGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkConnect, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkDisconnect, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsPendingMutationsGet, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkCreate, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, analyticsLink, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkReplace, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, analyticsLink, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkDrop, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, linkName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, dataverseName, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_analyticsLinkGetAll, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingUpsertFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, function, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingDropFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingDeployFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingUndeployFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingPauseFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingResumeFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingGetFunction, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingGetAllFunctions, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_eventingGetStatus, 0, 0, 1)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_coreSpanCreate, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, name, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, parentSpan, IS_MIXED, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_coreSpanEnd, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, span, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_coreSpanAddTag, 0, 0, 3)
ZEND_ARG_TYPE_INFO(0, span, IS_MIXED, 0)
ZEND_ARG_TYPE_INFO(0, key, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, value, IS_MIXED, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_coreMeterRecordOperationDuration, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, duration_us, IS_LONG, 0)
ZEND_ARG_TYPE_INFO(0, tags, IS_ARRAY, 0)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQuery, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, prompt, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, keyspaces, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryBeginChat, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_TYPE_INFO(0, keyspaces, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryAttachChat, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, handle, IS_ARRAY, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryAsk, 0, 0, 3)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_INFO(0, chatState)
ZEND_ARG_TYPE_INFO(0, prompt, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryPause, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_INFO(0, chatState)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryResume, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_INFO(0, chatState)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryEnd, 0, 0, 2)
ZEND_ARG_INFO(0, connection)
ZEND_ARG_INFO(0, chatState)
ZEND_ARG_TYPE_INFO(0, options, IS_ARRAY, 1)
ZEND_ARG_TYPE_INFO(1, spans, IS_ARRAY, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryChatHandle, 0, 0, 1)
ZEND_ARG_INFO(0, chatState)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryHandleToJson, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, chatId, IS_STRING, 0)
ZEND_ARG_TYPE_INFO(0, owner, IS_STRING, 1)
ZEND_END_ARG_INFO()

ZEND_BEGIN_ARG_INFO_EX(ai_CouchbaseExtension_conversationalQueryHandleFromJson, 0, 0, 1)
ZEND_ARG_TYPE_INFO(0, json, IS_STRING, 0)
ZEND_END_ARG_INFO()

// clang-format off
static zend_function_entry couchbase_functions[] = {
        ZEND_NS_FE("Couchbase\\Extension", notifyFork, ai_CouchbaseExtension_notifyFork)
        ZEND_NS_FE("Couchbase\\Extension", holdLogSinkForTest, ai_CouchbaseExtension_holdLogSinkForTest)
        ZEND_NS_FE("Couchbase\\Extension", allowEnterpriseAnalytics, ai_CouchbaseExtension_allowEnterpriseAnalytics)
        ZEND_NS_FE("Couchbase\\Extension", version, ai_CouchbaseExtension_version)
        ZEND_NS_FE("Couchbase\\Extension", clusterVersion, ai_CouchbaseExtension_clusterVersion)
        ZEND_NS_FE("Couchbase\\Extension", clusterLabels, ai_CouchbaseExtension_clusterLabels)
        ZEND_NS_FE("Couchbase\\Extension", replicasConfiguredForBucket, ai_CouchbaseExtension_replicasConfiguredForBucket)
        ZEND_NS_FE("Couchbase\\Extension", createConnection, ai_CouchbaseExtension_createConnection)
        ZEND_NS_FE("Couchbase\\Extension", closeConnection, ai_CouchbaseExtension_closeConnection)
        ZEND_NS_FE("Couchbase\\Extension", openBucket, ai_CouchbaseExtension_openBucket)
        ZEND_NS_FE("Couchbase\\Extension", closeBucket, ai_CouchbaseExtension_closeBucket)
        ZEND_NS_FE("Couchbase\\Extension", authenticatorSet, ai_CouchbaseExtension_authenticatorSet)
        ZEND_NS_FE("Couchbase\\Extension", documentUpsert, ai_CouchbaseExtension_documentUpsert)
        ZEND_NS_FE("Couchbase\\Extension", documentInsert, ai_CouchbaseExtension_documentInsert)
        ZEND_NS_FE("Couchbase\\Extension", documentReplace, ai_CouchbaseExtension_documentReplace)
        ZEND_NS_FE("Couchbase\\Extension", documentAppend, ai_CouchbaseExtension_documentAppend)
        ZEND_NS_FE("Couchbase\\Extension", documentPrepend, ai_CouchbaseExtension_documentPrepend)
        ZEND_NS_FE("Couchbase\\Extension", documentIncrement, ai_CouchbaseExtension_documentIncrement)
        ZEND_NS_FE("Couchbase\\Extension", documentDecrement, ai_CouchbaseExtension_documentDecrement)
        ZEND_NS_FE("Couchbase\\Extension", documentGet, ai_CouchbaseExtension_documentGet)
        ZEND_NS_FE("Couchbase\\Extension", documentGetAnyReplica, ai_CouchbaseExtension_documentGetAnyReplica)
        ZEND_NS_FE("Couchbase\\Extension", documentGetAllReplicas, ai_CouchbaseExtension_documentGetAllReplicas)
        ZEND_NS_FE("Couchbase\\Extension", documentGetReplica, ai_CouchbaseExtension_documentGetReplica)
        ZEND_NS_FE("Couchbase\\Extension", documentGetAndTouch, ai_CouchbaseExtension_documentGetAndTouch)
        ZEND_NS_FE("Couchbase\\Extension", documentGetAndLock, ai_CouchbaseExtension_documentGetAndLock)
        ZEND_NS_FE("Couchbase\\Extension", documentUnlock, ai_CouchbaseExtension_documentUnlock)
        ZEND_NS_FE("Couchbase\\Extension", documentRemove, ai_CouchbaseExtension_documentRemove)
        ZEND_NS_FE("Couchbase\\Extension", documentTouch, ai_CouchbaseExtension_documentTouch)
        ZEND_NS_FE("Couchbase\\Extension", documentExists, ai_CouchbaseExtension_documentExists)
        ZEND_NS_FE("Couchbase\\Extension", documentMutateIn, ai_CouchbaseExtension_documentMutateIn)
        ZEND_NS_FE("Couchbase\\Extension", documentLookupIn, ai_CouchbaseExtension_documentLookupIn)
        ZEND_NS_FE("Couchbase\\Extension", createDocumentScanResult, ai_CouchbaseExtension_createDocumentScanResult)
        ZEND_NS_FE("Couchbase\\Extension", documentScanNextItem, ai_CouchbaseExtension_documentScanNextItem)
        ZEND_NS_FE("Couchbase\\Extension", documentScanCollectSpans, ai_CouchbaseExtension_documentScanCollectSpans)
        ZEND_NS_FE("Couchbase\\Extension", documentLookupInAnyReplica, ai_CouchbaseExtension_documentLookupInAnyReplica)
        ZEND_NS_FE("Couchbase\\Extension", documentLookupInAllReplicas, ai_CouchbaseExtension_documentLookupInAllReplicas)
        ZEND_NS_FE("Couchbase\\Extension", documentGetMulti, ai_CouchbaseExtension_documentGetMulti)
        ZEND_NS_FE("Couchbase\\Extension", documentRemoveMulti, ai_CouchbaseExtension_documentRemoveMulti)
        ZEND_NS_FE("Couchbase\\Extension", documentUpsertMulti, ai_CouchbaseExtension_documentUpsertMulti)
        ZEND_NS_FE("Couchbase\\Extension", query, ai_CouchbaseExtension_query)
        ZEND_NS_FE("Couchbase\\Extension", analyticsQuery, ai_CouchbaseExtension_analyticsQuery)
        ZEND_NS_FE("Couchbase\\Extension", viewQuery, ai_CouchbaseExtension_viewQuery)
        ZEND_NS_FE("Couchbase\\Extension", searchQuery, ai_CouchbaseExtension_searchQuery)
        ZEND_NS_FE("Couchbase\\Extension", vectorSearch, ai_CouchbaseExtension_vectorSearch)
        ZEND_NS_FE("Couchbase\\Extension", ping, ai_CouchbaseExtension_ping)
        ZEND_NS_FE("Couchbase\\Extension", diagnostics, ai_CouchbaseExtension_diagnostics)
        ZEND_NS_FE("Couchbase\\Extension", waitUntilReady, ai_CouchbaseExtension_waitUntilReady)

        ZEND_NS_FE("Couchbase\\Extension", createTransactions, ai_CouchbaseExtension_createTransactions)
        ZEND_NS_FE("Couchbase\\Extension", createTransactionContext, ai_CouchbaseExtension_createTransactionContext)
        ZEND_NS_FE("Couchbase\\Extension", transactionNewAttempt, ai_CouchbaseExtension_transactionNewAttempt)
        ZEND_NS_FE("Couchbase\\Extension", transactionCommit, ai_CouchbaseExtension_transactionCommit)
        ZEND_NS_FE("Couchbase\\Extension", transactionRollback, ai_CouchbaseExtension_transactionRollback)
        ZEND_NS_FE("Couchbase\\Extension", transactionGet, ai_CouchbaseExtension_transactionGet)
        ZEND_NS_FE("Couchbase\\Extension", transactionGetReplicaFromPreferredServerGroup, ai_CouchbaseExtension_transactionGetReplicaFromPreferredServerGroup)
        ZEND_NS_FE("Couchbase\\Extension", transactionInsert, ai_CouchbaseExtension_transactionInsert)
        ZEND_NS_FE("Couchbase\\Extension", transactionReplace, ai_CouchbaseExtension_transactionReplace)
        ZEND_NS_FE("Couchbase\\Extension", transactionRemove, ai_CouchbaseExtension_transactionRemove)
        ZEND_NS_FE("Couchbase\\Extension", transactionQuery, ai_CouchbaseExtension_transactionQuery)
        ZEND_NS_FE("Couchbase\\Extension", transactionGetMulti, ai_CouchbaseExtension_transactionGetMulti)
        ZEND_NS_FE("Couchbase\\Extension", transactionGetMultiReplicasFromPreferredServerGroup, ai_CouchbaseExtension_transactionGetMultiReplicasFromPreferredServerGroup)

        ZEND_NS_FE("Couchbase\\Extension", searchIndexGet, ai_CouchbaseExtension_searchIndexGet)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexGetAll, ai_CouchbaseExtension_searchIndexGetAll)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexUpsert, ai_CouchbaseExtension_searchIndexUpsert)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexDrop, ai_CouchbaseExtension_searchIndexDrop)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexGetDocumentsCount, ai_CouchbaseExtension_searchIndexGetDocumentsCount)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexIngestPause, ai_CouchbaseExtension_searchIndexIngestPause)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexIngestResume, ai_CouchbaseExtension_searchIndexIngestResume)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexQueryingAllow, ai_CouchbaseExtension_searchIndexQueryingAllow)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexQueryingDisallow, ai_CouchbaseExtension_searchIndexQueryingDisallow)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexPlanFreeze, ai_CouchbaseExtension_searchIndexPlanFreeze)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexPlanUnfreeze, ai_CouchbaseExtension_searchIndexPlanUnfreeze)
        ZEND_NS_FE("Couchbase\\Extension", searchIndexDocumentAnalyze, ai_CouchbaseExtension_searchIndexDocumentAnalyze)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexGet, ai_CouchbaseExtension_scopeSearchIndexGet)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexGetAll, ai_CouchbaseExtension_scopeSearchIndexGetAll)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexUpsert, ai_CouchbaseExtension_scopeSearchIndexUpsert)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexDrop, ai_CouchbaseExtension_scopeSearchIndexDrop)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexGetDocumentsCount, ai_CouchbaseExtension_scopeSearchIndexGetDocumentsCount)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexIngestPause, ai_CouchbaseExtension_scopeSearchIndexIngestPause)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexIngestResume, ai_CouchbaseExtension_scopeSearchIndexIngestResume)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexQueryingAllow, ai_CouchbaseExtension_scopeSearchIndexQueryingAllow)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexQueryingDisallow, ai_CouchbaseExtension_scopeSearchIndexQueryingDisallow)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexPlanFreeze, ai_CouchbaseExtension_scopeSearchIndexPlanFreeze)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexPlanUnfreeze, ai_CouchbaseExtension_scopeSearchIndexPlanUnfreeze)
        ZEND_NS_FE("Couchbase\\Extension", scopeSearchIndexDocumentAnalyze, ai_CouchbaseExtension_scopeSearchIndexDocumentAnalyze)
        ZEND_NS_FE("Couchbase\\Extension", viewIndexUpsert, ai_CouchbaseExtension_viewIndexUpsert)
        ZEND_NS_FE("Couchbase\\Extension", bucketCreate, ai_CouchbaseExtension_bucketCreate)
        ZEND_NS_FE("Couchbase\\Extension", bucketUpdate, ai_CouchbaseExtension_bucketUpdate)
        ZEND_NS_FE("Couchbase\\Extension", bucketGet, ai_CouchbaseExtension_bucketGet)
        ZEND_NS_FE("Couchbase\\Extension", bucketGetAll, ai_CouchbaseExtension_bucketGetAll)
        ZEND_NS_FE("Couchbase\\Extension", bucketDrop, ai_CouchbaseExtension_bucketDrop)
        ZEND_NS_FE("Couchbase\\Extension", bucketFlush, ai_CouchbaseExtension_bucketFlush)
        ZEND_NS_FE("Couchbase\\Extension", scopeGetAll, ai_CouchbaseExtension_scopeGetAll)
        ZEND_NS_FE("Couchbase\\Extension", scopeCreate, ai_CouchbaseExtension_scopeCreate)
        ZEND_NS_FE("Couchbase\\Extension", scopeDrop, ai_CouchbaseExtension_scopeDrop)
        ZEND_NS_FE("Couchbase\\Extension", collectionCreate, ai_CouchbaseExtension_collectionCreate)
        ZEND_NS_FE("Couchbase\\Extension", collectionDrop, ai_CouchbaseExtension_collectionDrop)
        ZEND_NS_FE("Couchbase\\Extension", collectionUpdate, ai_CouchbaseExtension_collectionUpdate)
        ZEND_NS_FE("Couchbase\\Extension", userUpsert, ai_CouchbaseExtension_userUpsert)
        ZEND_NS_FE("Couchbase\\Extension", userGet, ai_CouchbaseExtension_userGet)
        ZEND_NS_FE("Couchbase\\Extension", userGetAll, ai_CouchbaseExtension_userGetAll)
        ZEND_NS_FE("Couchbase\\Extension", userDrop, ai_CouchbaseExtension_userDrop)
        ZEND_NS_FE("Couchbase\\Extension", passwordChange, ai_CouchbaseExtension_passwordChange)
        ZEND_NS_FE("Couchbase\\Extension", groupUpsert, ai_CouchbaseExtension_groupUpsert)
        ZEND_NS_FE("Couchbase\\Extension", groupGet, ai_CouchbaseExtension_groupGet)
        ZEND_NS_FE("Couchbase\\Extension", groupGetAll, ai_CouchbaseExtension_groupGetAll)
        ZEND_NS_FE("Couchbase\\Extension", groupDrop, ai_CouchbaseExtension_groupDrop)
        ZEND_NS_FE("Couchbase\\Extension", roleGetAll, ai_CouchbaseExtension_roleGetAll)

        ZEND_NS_FE("Couchbase\\Extension", queryIndexGetAll, ai_CouchbaseExtension_queryIndexGetAll)
        ZEND_NS_FE("Couchbase\\Extension", queryIndexCreate, ai_CouchbaseExtension_queryIndexCreate)
        ZEND_NS_FE("Couchbase\\Extension", queryIndexCreatePrimary, ai_CouchbaseExtension_queryIndexCreatePrimary)
        ZEND_NS_FE("Couchbase\\Extension", queryIndexDrop, ai_CouchbaseExtension_queryIndexDrop)
        ZEND_NS_FE("Couchbase\\Extension", queryIndexDropPrimary, ai_CouchbaseExtension_queryIndexDropPrimary)
        ZEND_NS_FE("Couchbase\\Extension", queryIndexBuildDeferred, ai_CouchbaseExtension_queryIndexBuildDeferred)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexGetAll, ai_CouchbaseExtension_collectionQueryIndexGetAll)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexCreate, ai_CouchbaseExtension_collectionQueryIndexCreate)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexCreatePrimary, ai_CouchbaseExtension_collectionQueryIndexCreatePrimary)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexDrop, ai_CouchbaseExtension_collectionQueryIndexDrop)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexDropPrimary, ai_CouchbaseExtension_collectionQueryIndexDropPrimary)
        ZEND_NS_FE("Couchbase\\Extension", collectionQueryIndexBuildDeferred, ai_CouchbaseExtension_collectionQueryIndexBuildDeferred)

        ZEND_NS_FE("Couchbase\\Extension", analyticsDataverseCreate, ai_CouchbaseExtension_analyticsDataverseCreate)
        ZEND_NS_FE("Couchbase\\Extension", analyticsDataverseDrop, ai_CouchbaseExtension_analyticsDataverseDrop)
        ZEND_NS_FE("Couchbase\\Extension", analyticsDatasetCreate, ai_CouchbaseExtension_analyticsDatasetCreate)
        ZEND_NS_FE("Couchbase\\Extension", analyticsDatasetDrop, ai_CouchbaseExtension_analyticsDatasetDrop)
        ZEND_NS_FE("Couchbase\\Extension", analyticsDatasetGetAll, ai_CouchbaseExtension_analyticsDatasetGetAll)
        ZEND_NS_FE("Couchbase\\Extension", analyticsIndexCreate, ai_CouchbaseExtension_analyticsIndexCreate)
        ZEND_NS_FE("Couchbase\\Extension", analyticsIndexDrop, ai_CouchbaseExtension_analyticsIndexDrop)
        ZEND_NS_FE("Couchbase\\Extension", analyticsIndexGetAll, ai_CouchbaseExtension_analyticsIndexGetAll)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkConnect, ai_CouchbaseExtension_analyticsLinkConnect)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkDisconnect, ai_CouchbaseExtension_analyticsLinkDisconnect)
        ZEND_NS_FE("Couchbase\\Extension", analyticsPendingMutationsGet, ai_CouchbaseExtension_analyticsPendingMutationsGet)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkCreate, ai_CouchbaseExtension_analyticsLinkCreate)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkReplace, ai_CouchbaseExtension_analyticsLinkReplace)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkDrop, ai_CouchbaseExtension_analyticsLinkDrop)
        ZEND_NS_FE("Couchbase\\Extension", analyticsLinkGetAll, ai_CouchbaseExtension_analyticsLinkGetAll)

        ZEND_NS_FE("Couchbase\\Extension", eventingUpsertFunction, ai_CouchbaseExtension_eventingUpsertFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingDropFunction, ai_CouchbaseExtension_eventingDropFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingDeployFunction, ai_CouchbaseExtension_eventingDeployFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingUndeployFunction, ai_CouchbaseExtension_eventingUndeployFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingPauseFunction, ai_CouchbaseExtension_eventingPauseFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingResumeFunction, ai_CouchbaseExtension_eventingResumeFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingGetFunction, ai_CouchbaseExtension_eventingGetFunction)
        ZEND_NS_FE("Couchbase\\Extension", eventingGetAllFunctions, ai_CouchbaseExtension_eventingGetAllFunctions)
        ZEND_NS_FE("Couchbase\\Extension", eventingGetStatus, ai_CouchbaseExtension_eventingGetStatus)

        ZEND_NS_FE("Couchbase\\Extension", coreSpanCreate, ai_CouchbaseExtension_coreSpanCreate)
        ZEND_NS_FE("Couchbase\\Extension", coreSpanEnd, ai_CouchbaseExtension_coreSpanEnd)
        ZEND_NS_FE("Couchbase\\Extension", coreSpanAddTag, ai_CouchbaseExtension_coreSpanAddTag)
        ZEND_NS_FE("Couchbase\\Extension", coreMeterRecordOperationDuration, ai_CouchbaseExtension_coreMeterRecordOperationDuration)

        ZEND_NS_FE("Couchbase\\Extension", conversationalQuery, ai_CouchbaseExtension_conversationalQuery)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryBeginChat, ai_CouchbaseExtension_conversationalQueryBeginChat)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryAttachChat, ai_CouchbaseExtension_conversationalQueryAttachChat)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryAsk, ai_CouchbaseExtension_conversationalQueryAsk)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryPause, ai_CouchbaseExtension_conversationalQueryPause)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryResume, ai_CouchbaseExtension_conversationalQueryResume)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryEnd, ai_CouchbaseExtension_conversationalQueryEnd)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryChatHandle, ai_CouchbaseExtension_conversationalQueryChatHandle)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryHandleToJson, ai_CouchbaseExtension_conversationalQueryHandleToJson)
        ZEND_NS_FE("Couchbase\\Extension", conversationalQueryHandleFromJson, ai_CouchbaseExtension_conversationalQueryHandleFromJson)
        PHP_FE_END
};

static zend_module_dep php_couchbase_deps[] = {
        ZEND_MOD_REQUIRED("json")
        ZEND_MOD_END
};
// clang-format on

zend_module_entry couchbase_module_entry = {
  STANDARD_MODULE_HEADER_EX,
  nullptr,
  php_couchbase_deps,
  PHP_COUCHBASE_EXTENSION_NAME,
  couchbase_functions,      /* extension function list */
  PHP_MINIT(couchbase),     /* extension-wide startup function */
  PHP_MSHUTDOWN(couchbase), /* extension-wide shutdown function */
  PHP_RINIT(couchbase),     /* per-request startup function */
  PHP_RSHUTDOWN(couchbase), /* per-request shutdown function */
  PHP_MINFO(couchbase),     /* information function */
  PHP_COUCHBASE_VERSION,
  PHP_MODULE_GLOBALS(couchbase),                 /* globals descriptor */
  PHP_GINIT(couchbase),                          /* globals ctor */
  nullptr,                                       /* globals dtor */
  ZEND_MODULE_POST_ZEND_DEACTIVATE_N(couchbase), /* post deactivate */
  STANDARD_MODULE_PROPERTIES_EX,
};

#ifdef ZTS
ZEND_TSRMLS_CACHE_DEFINE();
#endif
ZEND_GET_MODULE(couchbase)
