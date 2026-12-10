<?php

declare(strict_types=1);

use Couchbase\ClusterInterface;
use Couchbase\ConversationalAskOptions;
use Couchbase\ConversationalAttachChatOptions;
use Couchbase\ConversationalBeginChatOptions;
use Couchbase\ConversationalEndOptions;
use Couchbase\ConversationalKeyspace;
use Couchbase\ConversationalMetaData;
use Couchbase\ConversationalModelCredential;
use Couchbase\ConversationalModelOptions;
use Couchbase\ConversationalPauseOptions;
use Couchbase\ConversationalQueryChatHandle;
use Couchbase\ConversationalQueryChatInterface;
use Couchbase\ConversationalQueryOptions;
use Couchbase\ConversationalResult;
use Couchbase\ConversationalResumeOptions;
use Couchbase\ConversationalTokenUsage;
use Couchbase\Exception\InvalidArgumentException;
use Couchbase\QueryScanConsistency;
use Couchbase\RawJsonTranscoder;
use Couchbase\RequestSpan;

function isConversationalOp(string $op): bool
{
    return str_starts_with($op, 'conversational_query');
}

function performConversationalOperation(
    ClusterInterface $cluster,
    array $body,
    int &$elapsedNanos,
    ?string &$updatedHandleJson,
    ?RequestSpan $parentSpan = null
): array {
    $cqReq = $body['conversational'] ?? [];
    $cq = $cluster->conversationalQuery();
    $contentAs = ($body['contentAs'] ?? '') !== '' ? $body['contentAs'] : 'json_object';

    switch ($body['op']) {
        case 'conversational_query':
            $keyspaces = buildConversationalKeyspaces($cqReq['keyspaces'] ?? []);
            $options = buildConversationalQueryOptions($cqReq, $contentAs, $parentSpan);
            $prompt = (string) ($cqReq['prompt'] ?? '');
            $result = timed(fn() => $cq->query($prompt, $keyspaces, $options), $elapsedNanos);
            return [
                'conversational' => [
                    'queryResult' => conversationalResultToWire($result, $contentAs),
                ],
            ];

        case 'conversational_query_begin_chat':
            $keyspaces = buildConversationalKeyspaces($cqReq['keyspaces'] ?? []);
            $options = buildConversationalBeginChatOptions($cqReq, $parentSpan);
            $chat = timed(fn() => $cq->beginChat($keyspaces, $options), $elapsedNanos);
            return [
                'conversational' => [
                    'handleJson' => $chat->handle()->toJson(),
                ],
            ];

        case 'conversational_query_attach_chat':
            $handleJson = (string) ($cqReq['handleJson'] ?? '');
            $options = buildConversationalAttachChatOptions($cqReq);
            $chat = timed(function () use ($cq, $handleJson, $options) {
                $handle = ConversationalQueryChatHandle::fromJson($handleJson);
                return $cq->attachChat($handle, $options);
            }, $elapsedNanos);
            return [
                'conversational' => [
                    'handleJson' => $chat->handle()->toJson(),
                ],
            ];

        case 'conversational_query_chat_handle':
            $chatState = $cqReq['chatState'] ?? [];
            $handleJson = timed(function () use ($cq, $chatState) {
                $chat = reattachChatState($cq, $chatState);
                return $chat->handle()->toJson();
            }, $elapsedNanos);
            return [
                'conversational' => [
                    'handleJson' => $handleJson,
                ],
            ];

        case 'conversational_query_chat_ask':
            $chatState = $cqReq['chatState'] ?? [];
            $options = buildConversationalAskOptions($cqReq, $contentAs, $parentSpan);
            $prompt = (string) ($cqReq['prompt'] ?? '');
            $chat = null;
            try {
                $result = timed(function () use ($cq, $chatState, $prompt, $options, &$chat) {
                    $chat = reattachChatState($cq, $chatState);
                    return $chat->ask($prompt, $options);
                }, $elapsedNanos);
                $updatedHandleJson = safeChatHandleJson($chat);
                return [
                    'conversational' => [
                        'queryResult' => conversationalResultToWire($result, $contentAs),
                        'handleJson' => $updatedHandleJson,
                    ],
                ];
            } catch (\Throwable $e) {
                $updatedHandleJson = safeChatHandleJson($chat);
                throw $e;
            }

        case 'conversational_query_chat_pause':
            $chatState = $cqReq['chatState'] ?? [];
            $options = buildConversationalPauseOptions($cqReq, $parentSpan);
            $chat = null;
            try {
                $meta = timed(function () use ($cq, $chatState, $options, &$chat) {
                    $chat = reattachChatState($cq, $chatState);
                    return $chat->pause($options);
                }, $elapsedNanos);
                $updatedHandleJson = safeChatHandleJson($chat);
                return [
                    'conversational' => [
                        'metaData' => conversationalMetaToWire($meta),
                        'handleJson' => $updatedHandleJson,
                    ],
                ];
            } catch (\Throwable $e) {
                $updatedHandleJson = safeChatHandleJson($chat);
                throw $e;
            }

        case 'conversational_query_chat_resume':
            $chatState = $cqReq['chatState'] ?? [];
            $options = buildConversationalResumeOptions($cqReq, $parentSpan);
            $chat = null;
            try {
                $meta = timed(function () use ($cq, $chatState, $options, &$chat) {
                    $chat = reattachChatState($cq, $chatState);
                    return $chat->resume($options);
                }, $elapsedNanos);
                $updatedHandleJson = safeChatHandleJson($chat);
                return [
                    'conversational' => [
                        'metaData' => conversationalMetaToWire($meta),
                        'handleJson' => $updatedHandleJson,
                    ],
                ];
            } catch (\Throwable $e) {
                $updatedHandleJson = safeChatHandleJson($chat);
                throw $e;
            }

        case 'conversational_query_chat_end':
            $chatState = $cqReq['chatState'] ?? [];
            $options = buildConversationalEndOptions($cqReq, $parentSpan);
            $chat = null;
            try {
                $meta = timed(function () use ($cq, $chatState, $options, &$chat) {
                    $chat = reattachChatState($cq, $chatState);
                    return $chat->end($options);
                }, $elapsedNanos);
                return [
                    'conversational' => [
                        'metaData' => conversationalMetaToWire($meta),
                        'closed' => true,
                    ],
                ];
            } catch (\Throwable $e) {
                $updatedHandleJson = safeChatHandleJson($chat);
                throw $e;
            }

        default:
            throw new \RuntimeException("unknown conversational op {$body['op']}");
    }
}

function reattachChatState(
    \Couchbase\ConversationalQueryInterface $cq,
    array $chatState
): ConversationalQueryChatInterface {
    if (!empty($chatState['closed'])) {
        throw new InvalidArgumentException('conversational query chat is closed');
    }
    $handle = ConversationalQueryChatHandle::fromJson((string) ($chatState['handleJson'] ?? ''));
    $attachOpts = buildConversationalAttachChatOptions($chatState);
    return $cq->attachChat($handle, $attachOpts);
}

function safeChatHandleJson(?ConversationalQueryChatInterface $chat): ?string
{
    if ($chat === null) {
        return null;
    }
    try {
        return $chat->handle()->toJson();
    } catch (\Throwable $ignored) {
        return null;
    }
}

/**
 * @return ConversationalKeyspace[]
 */
function buildConversationalKeyspaces(array $items): array
{
    $out = [];
    foreach ($items as $item) {
        $out[] = new ConversationalKeyspace(
            (string) $item['bucketName'],
            (string) $item['scopeName'],
            (string) $item['collectionName']
        );
    }
    return $out;
}

function buildConversationalModelOptions(array $m): ConversationalModelOptions
{
    $model = ConversationalModelOptions::build();
    if (isset($m['provider'])) {
        $model->provider((string) $m['provider']);
    }
    if (isset($m['name'])) {
        $model->name((string) $m['name']);
    }
    if (isset($m['endpoint'])) {
        $model->endpoint((string) $m['endpoint']);
    }
    if (isset($m['outputTokenLimit'])) {
        $model->outputTokenLimit((int) $m['outputTokenLimit']);
    }
    if (isset($m['moderation'])) {
        $model->moderation((bool) $m['moderation']);
    }
    if (isset($m['raw']) && is_array($m['raw'])) {
        foreach ($m['raw'] as $k => $v) {
            $model->raw((string) $k, decodeRawJsonParameter((string) $k, (string) $v));
        }
    }
    return $model;
}

function buildConversationalModelCredential(array $c): ConversationalModelCredential
{
    return match ($c['type'] ?? '') {
        'capella' => ConversationalModelCredential::capella(
            (string) ($c['email'] ?? ''),
            (string) ($c['password'] ?? ''),
            (string) ($c['organizationId'] ?? '')
        ),
        'credentialStore' => ConversationalModelCredential::credentialStore(
            (string) ($c['credentialName'] ?? '')
        ),
        'apiKey' => ConversationalModelCredential::apiKey((string) ($c['key'] ?? '')),
        default => throw new \RuntimeException("unknown credential type " . (string) ($c['type'] ?? '')),
    };
}

function buildConversationalQueryOptions(
    array $req,
    string $contentAs = 'json_object',
    ?RequestSpan $parentSpan = null
): ConversationalQueryOptions {
    $options = ConversationalQueryOptions::build();
    $options->transcoder($contentAs === 'byte_array' ? RawJsonTranscoder::getInstance() : objectModeJsonTranscoder());

    if (isset($req['model'])) {
        $options->model(buildConversationalModelOptions($req['model']));
    }
    if (isset($req['credential'])) {
        $options->credential(buildConversationalModelCredential($req['credential']));
    }
    if (isset($req['useKnowledge'])) {
        $options->useKnowledge((bool) $req['useKnowledge']);
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
    }
    applyCommonConversationalQueryOptions($options, $req);
    return $options;
}

function buildConversationalAskOptions(
    array $req,
    string $contentAs = 'json_object',
    ?RequestSpan $parentSpan = null
): ConversationalAskOptions {
    $options = ConversationalAskOptions::build();
    $options->transcoder($contentAs === 'byte_array' ? RawJsonTranscoder::getInstance() : objectModeJsonTranscoder());
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
    }
    applyCommonConversationalQueryOptions($options, $req);
    return $options;
}

function applyCommonConversationalQueryOptions(
    ConversationalQueryOptions|ConversationalAskOptions $options,
    array $req
): void {
    if (isset($req['hint'])) {
        $options->hint((string) $req['hint']);
    }
    if (isset($req['execute'])) {
        $options->execute((bool) $req['execute']);
    }
    if (isset($req['output'])) {
        $options->output((string) $req['output']);
    }
    if (isset($req['scanConsistency'])) {
        $options->scanConsistency(conversationalScanConsistency((string) $req['scanConsistency']));
    }
    if (isset($req['consistentWith'])) {
        $options->consistentWith(mutationState($req['consistentWith']));
    }
    if (isset($req['scanWaitMillis'])) {
        $options->scanWait((int) $req['scanWaitMillis']);
    }
    if (isset($req['useReplica'])) {
        $options->useReplica((bool) $req['useReplica']);
    }
    if (isset($req['clientContextId'])) {
        $options->clientContextId((string) $req['clientContextId']);
    }
    if (isset($req['metrics'])) {
        $options->metrics((bool) $req['metrics']);
    }
    if (isset($req['profile'])) {
        $options->profile((string) $req['profile']);
    }
    if (isset($req['timeoutMillis'])) {
        $options->timeout((int) $req['timeoutMillis']);
    }
    if (isset($req['rawParameters']) && is_array($req['rawParameters'])) {
        foreach ($req['rawParameters'] as $k => $v) {
            $options->raw((string) $k, decodeRawJsonParameter((string) $k, (string) $v));
        }
    }
}

function buildConversationalBeginChatOptions(
    array $req,
    ?RequestSpan $parentSpan = null
): ?ConversationalBeginChatOptions {
    $options = ConversationalBeginChatOptions::build();
    $hasAny = false;
    if (isset($req['model'])) {
        $options->model(buildConversationalModelOptions($req['model']));
        $hasAny = true;
    }
    if (isset($req['credential'])) {
        $options->credential(buildConversationalModelCredential($req['credential']));
        $hasAny = true;
    }
    if (isset($req['inactivityTimeoutMillis'])) {
        $options->inactivityTimeout((int) $req['inactivityTimeoutMillis']);
        $hasAny = true;
    }
    if (isset($req['useKnowledge'])) {
        $options->useKnowledge((bool) $req['useKnowledge']);
        $hasAny = true;
    }
    if (isset($req['timeoutMillis'])) {
        $options->timeout((int) $req['timeoutMillis']);
        $hasAny = true;
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
        $hasAny = true;
    }
    return $hasAny ? $options : null;
}

function buildConversationalAttachChatOptions(array $req): ?ConversationalAttachChatOptions
{
    $options = ConversationalAttachChatOptions::build();
    $hasAny = false;
    if (isset($req['model'])) {
        $options->model(buildConversationalModelOptions($req['model']));
        $hasAny = true;
    }
    if (isset($req['credential'])) {
        $options->credential(buildConversationalModelCredential($req['credential']));
        $hasAny = true;
    }
    return $hasAny ? $options : null;
}

function buildConversationalPauseOptions(
    array $req,
    ?RequestSpan $parentSpan = null
): ?ConversationalPauseOptions {
    $options = ConversationalPauseOptions::build();
    $hasAny = false;
    if (isset($req['summarize'])) {
        $options->summarize((bool) $req['summarize']);
        $hasAny = true;
    }
    if (isset($req['timeoutMillis'])) {
        $options->timeout((int) $req['timeoutMillis']);
        $hasAny = true;
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
        $hasAny = true;
    }
    return $hasAny ? $options : null;
}

function buildConversationalResumeOptions(
    array $req,
    ?RequestSpan $parentSpan = null
): ?ConversationalResumeOptions {
    if (!isset($req['timeoutMillis']) && $parentSpan === null) {
        return null;
    }
    $options = ConversationalResumeOptions::build();
    if (isset($req['timeoutMillis'])) {
        $options->timeout((int) $req['timeoutMillis']);
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
    }
    return $options;
}

function buildConversationalEndOptions(
    array $req,
    ?RequestSpan $parentSpan = null
): ?ConversationalEndOptions {
    if (!isset($req['timeoutMillis']) && $parentSpan === null) {
        return null;
    }
    $options = ConversationalEndOptions::build();
    if (isset($req['timeoutMillis'])) {
        $options->timeout((int) $req['timeoutMillis']);
    }
    if ($parentSpan !== null) {
        $options->parentSpan($parentSpan);
    }
    return $options;
}

function conversationalScanConsistency(string $consistency): string
{
    return match ($consistency) {
        'NOT_BOUNDED' => QueryScanConsistency::NOT_BOUNDED,
        'REQUEST_PLUS' => QueryScanConsistency::REQUEST_PLUS,
        default => throw new \RuntimeException("unknown scan consistency {$consistency}"),
    };
}

/**
 * @return mixed
 */
function decodeRawJsonParameter(string $key, string $json)
{
    try {
        return json_decode($json, false, 512, JSON_THROW_ON_ERROR);
    } catch (\JsonException $e) {
        throw new InvalidArgumentException("Invalid JSON for raw parameter '{$key}': " . $e->getMessage(), 0, $e);
    }
}

function conversationalResultToWire(ConversationalResult $result, string $contentAs): array
{
    // Read generatedStatement() before iterating rows(), per RFC-0086 and the FIT proto.
    $generatedStatement = $result->generatedStatement();
    $rows = [];
    foreach ($result->rows() as $row) {
        $rows[] = encodeContentAs($row, $contentAs);
    }

    $out = [
        'rows' => $rows,
        'metaData' => conversationalMetaToWire($result->metaData()),
    ];
    if ($generatedStatement !== null) {
        $out['generatedStatement'] = $generatedStatement;
    }
    return $out;
}

function conversationalMetaToWire(ConversationalMetaData $meta): array
{
    $out = [
        'requestId' => $meta->requestId(),
        'clientContextId' => $meta->clientContextId(),
        'status' => $meta->status(),
    ];

    $warnings = [];
    foreach ($meta->warnings() as $w) {
        $warnings[] = [
            'code' => $w->code(),
            'message' => $w->message(),
        ];
    }
    if (count($warnings) > 0) {
        $out['warnings'] = $warnings;
    }

    $metrics = $meta->metrics();
    if ($metrics !== null) {
        $out['metrics'] = $metrics;
    }

    $profile = $meta->profile();
    if ($profile !== null) {
        $out['profile'] = json_encode($profile, JSON_THROW_ON_ERROR);
    }

    $requestTokens = $meta->requestTokens();
    if ($requestTokens !== null) {
        $out['requestTokens'] = conversationalTokenUsageToWire($requestTokens);
    }

    $chatTokens = $meta->chatTokens();
    if ($chatTokens !== null) {
        $out['chatTokens'] = conversationalTokenUsageToWire($chatTokens);
    }

    $nlpTime = $meta->naturalLanguageProcessingTime();
    if ($nlpTime !== null) {
        $out['naturalLanguageProcessingTime'] = $nlpTime;
    }

    $executed = $meta->generatedStatementExecuted();
    if ($executed !== null) {
        $out['generatedStatementExecuted'] = $executed;
    }

    return $out;
}

function conversationalTokenUsageToWire(ConversationalTokenUsage $usage): object
{
    $out = [];
    if ($usage->promptTokens() !== null) {
        $out['promptTokens'] = $usage->promptTokens();
    }
    if ($usage->completionTokens() !== null) {
        $out['completionTokens'] = $usage->completionTokens();
    }
    if ($usage->totalTokens() !== null) {
        $out['totalTokens'] = $usage->totalTokens();
    }
    return (object) $out;
}
