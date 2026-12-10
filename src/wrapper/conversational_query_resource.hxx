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

#pragma once

#include "api_visibility.hxx"

#include "connection_handle.hxx"
#include "core_error_info.hxx"

#include <Zend/zend_API.h>

#include <memory>
#include <utility>

namespace couchbase::core::impl
{
class chat_state;
} // namespace couchbase::core::impl

namespace couchbase::php
{
class conversational_chat_resource
{
public:
  COUCHBASE_API
  explicit conversational_chat_resource(std::shared_ptr<core::impl::chat_state> state);

  [[nodiscard]] COUCHBASE_API auto state() const -> std::shared_ptr<core::impl::chat_state>;

private:
  std::shared_ptr<core::impl::chat_state> state_;
};

COUCHBASE_API void
destroy_conversational_chat_resource(zend_resource* res);

COUCHBASE_API void
set_conversational_chat_destructor_id(int id);

COUCHBASE_API auto
get_conversational_chat_destructor_id() -> int;

COUCHBASE_API auto
conversational_query(connection_handle* connection,
                     zval* return_value,
                     zval* spans,
                     const zend_string* prompt,
                     const zval* keyspaces,
                     const zval* options) -> core_error_info;

COUCHBASE_API auto
conversational_query_begin_chat(connection_handle* connection,
                                zval* spans,
                                const zval* keyspaces,
                                const zval* options) -> std::pair<zend_resource*, core_error_info>;

COUCHBASE_API auto
conversational_query_attach_chat(const zval* handle, const zval* options)
  -> std::pair<zend_resource*, core_error_info>;

COUCHBASE_API auto
conversational_query_ask(connection_handle* connection,
                         const conversational_chat_resource* chat,
                         zval* return_value,
                         zval* spans,
                         const zend_string* prompt,
                         const zval* options) -> core_error_info;

COUCHBASE_API auto
conversational_query_pause(connection_handle* connection,
                           const conversational_chat_resource* chat,
                           zval* return_value,
                           zval* spans,
                           const zval* options) -> core_error_info;

COUCHBASE_API auto
conversational_query_resume(connection_handle* connection,
                            const conversational_chat_resource* chat,
                            zval* return_value,
                            zval* spans,
                            const zval* options) -> core_error_info;

COUCHBASE_API auto
conversational_query_end(connection_handle* connection,
                         const conversational_chat_resource* chat,
                         zval* return_value,
                         zval* spans,
                         const zval* options) -> core_error_info;

COUCHBASE_API auto
conversational_query_chat_handle(const conversational_chat_resource* chat, zval* return_value)
  -> core_error_info;

COUCHBASE_API auto
conversational_query_handle_to_json(zval* return_value,
                                    const zend_string* chat_id,
                                    const zend_string* owner) -> core_error_info;

COUCHBASE_API auto
conversational_query_handle_from_json(zval* return_value, const zend_string* json)
  -> core_error_info;
} // namespace couchbase::php
