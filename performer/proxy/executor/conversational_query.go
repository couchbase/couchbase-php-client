package executor

import (
	"errors"
	"fmt"
	"strings"
	"time"

	"google.golang.org/protobuf/types/known/durationpb"
	"google.golang.org/protobuf/types/known/timestamppb"

	"github.com/couchbaselabs/transactions-fit-performer/connections"
	"github.com/couchbaselabs/transactions-fit-performer/phpbackend"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/run"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/sdk"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/sdk/cluster/conversationalquery"
	sdkQuery "github.com/couchbaselabs/transactions-fit-performer/protocol/sdk/query"
	"github.com/couchbaselabs/transactions-fit-performer/protocol/shared"
	"github.com/couchbaselabs/transactions-fit-performer/sender"
)

func (e *Executor) performConversationalQuery(cmd *conversationalquery.Command, returnResult bool,
	sender sender.ResultSender) bool {

	switch op := cmd.Command.(type) {
	case *conversationalquery.Command_Query:
		return e.performConversationalOneShot(op.Query, returnResult, sender)
	case *conversationalquery.Command_BeginChat:
		return e.performConversationalBeginChat(op.BeginChat, returnResult, sender)
	case *conversationalquery.Command_AttachChat:
		return e.performConversationalAttachChat(op.AttachChat, returnResult, sender)
	case *conversationalquery.Command_Chat:
		return e.performConversationalChatCommand(op.Chat, returnResult, sender)
	default:
		e.sendUnimplemented(fmt.Sprintf("conversational_query %T", op), sender)
		return false
	}
}

func (e *Executor) performConversationalOneShot(cmd *conversationalquery.Query, returnResult bool,
	sender sender.ResultSender) bool {

	prompt := cmd.Prompt
	cqReq := &phpbackend.ConversationalRequest{
		Prompt:    &prompt,
		Keyspaces: conversationalKeyspaces(cmd.Keyspaces),
	}
	var parentSpanID *string
	if opts := cmd.Options; opts != nil {
		parentSpanID = opts.ParentSpanId
		if opts.Model != nil {
			cqReq.Model = conversationalModelOptions(opts.Model)
		}
		if opts.Credential != nil {
			cred, err := conversationalModelCredential(opts.Credential)
			if err != nil {
				e.sendSDKError(err, sender)
				return false
			}
			cqReq.Credential = cred
		}
		cqReq.Hint = opts.Hint
		cqReq.Execute = opts.Execute
		if opts.Output != nil {
			out, err := conversationalOutput(*opts.Output)
			if err != nil {
				e.sendSDKError(err, sender)
				return false
			}
			cqReq.Output = &out
		}
		cqReq.UseKnowledge = opts.UseKnowledge
		if opts.ScanConsistency != nil {
			sc := opts.ScanConsistency.String()
			cqReq.ScanConsistency = &sc
		}
		if opts.ConsistentWith != nil {
			cqReq.ConsistentWith = mutationTokens(opts.ConsistentWith)
		}
		cqReq.ScanWaitMillis = opts.ScanWaitMillis
		cqReq.UseReplica = opts.UseReplica
		cqReq.ClientContextId = opts.ClientContextId
		cqReq.Metrics = opts.Metrics
		cqReq.Profile = opts.Profile
		cqReq.TimeoutMillis = opts.TimeoutMillis
		if len(opts.RawParameters) > 0 {
			cqReq.RawParameters = opts.RawParameters
		}
	}

	return e.perform(phpbackend.ExecuteRequest{
		Op:             "conversational_query",
		ContentAs:      contentAsToString(cmd.ContentAs),
		Conversational: cqReq,
		ParentSpanId:   parentSpanID,
	}, nil, conversationalQueryResult, returnResult, sender)
}

func (e *Executor) performConversationalBeginChat(cmd *conversationalquery.BeginChat, returnResult bool,
	sender sender.ResultSender) bool {

	cqReq := &phpbackend.ConversationalRequest{
		Keyspaces: conversationalKeyspaces(cmd.Keyspaces),
	}
	var parentSpanID *string
	if opts := cmd.Options; opts != nil {
		parentSpanID = opts.ParentSpanId
		if opts.Model != nil {
			cqReq.Model = conversationalModelOptions(opts.Model)
		}
		if opts.Credential != nil {
			cred, err := conversationalModelCredential(opts.Credential)
			if err != nil {
				e.sendSDKError(err, sender)
				return false
			}
			cqReq.Credential = cred
		}
		cqReq.InactivityTimeoutMillis = opts.InactivityTimeoutMillis
		cqReq.UseKnowledge = opts.UseKnowledge
		cqReq.TimeoutMillis = opts.TimeoutMillis
	}

	resp, result := e.send(phpbackend.ExecuteRequest{
		Op:             "conversational_query_begin_chat",
		Conversational: cqReq,
		ParentSpanId:   parentSpanID,
	}, nil, sender)
	if resp == nil {
		return false
	}
	if resp.Conversational == nil || resp.Conversational.HandleJson == nil {
		e.sendSDKError(errors.New("php backend did not return handleJson for begin_chat"), sender)
		return false
	}

	e.chats.Put(cmd.ChatRef, connections.ChatState{
		HandleJSON: *resp.Conversational.HandleJson,
		Model:      cqReq.Model,
		Credential: cqReq.Credential,
		Closed:     false,
	})

	return e.finishConversational(resp, result, conversationalHandleResult, returnResult, sender)
}

func (e *Executor) performConversationalAttachChat(cmd *conversationalquery.AttachChat, returnResult bool,
	sender sender.ResultSender) bool {

	handleJSON := cmd.HandleJson
	cqReq := &phpbackend.ConversationalRequest{
		HandleJson: &handleJSON,
	}
	if opts := cmd.Options; opts != nil {
		if opts.Model != nil {
			cqReq.Model = conversationalModelOptions(opts.Model)
		}
		if opts.Credential != nil {
			cred, err := conversationalModelCredential(opts.Credential)
			if err != nil {
				e.sendSDKError(err, sender)
				return false
			}
			cqReq.Credential = cred
		}
	}

	resp, result := e.send(phpbackend.ExecuteRequest{
		Op:             "conversational_query_attach_chat",
		Conversational: cqReq,
	}, nil, sender)
	if resp == nil {
		return false
	}
	if resp.Conversational == nil || resp.Conversational.HandleJson == nil {
		e.sendSDKError(errors.New("php backend did not return handleJson for attach_chat"), sender)
		return false
	}

	e.chats.Put(cmd.ChatRef, connections.ChatState{
		HandleJSON: *resp.Conversational.HandleJson,
		Model:      cqReq.Model,
		Credential: cqReq.Credential,
		Closed:     false,
	})

	return e.finishConversational(resp, result, conversationalHandleResult, returnResult, sender)
}

func (e *Executor) performConversationalChatCommand(cmd *conversationalquery.ChatCommand, returnResult bool,
	sender sender.ResultSender) bool {

	state, err := e.chats.Get(cmd.ChatRef)
	if err != nil {
		e.sendSDKError(err, sender)
		return false
	}
	wireState := &phpbackend.ConversationalChatState{
		HandleJson: state.HandleJSON,
		Model:      state.Model,
		Credential: state.Credential,
		Closed:     state.Closed,
	}

	var req phpbackend.ExecuteRequest
	var shaper resultShaper
	isReadOnly := false

	switch op := cmd.Command.(type) {
	case *conversationalquery.ChatCommand_Ask:
		prompt := op.Ask.Prompt
		cqReq := &phpbackend.ConversationalRequest{
			Prompt:    &prompt,
			ChatState: wireState,
		}
		var parentSpanID *string
		if opts := op.Ask.Options; opts != nil {
			parentSpanID = opts.ParentSpanId
			cqReq.Hint = opts.Hint
			cqReq.Execute = opts.Execute
			if opts.Output != nil {
				out, err := conversationalOutput(*opts.Output)
				if err != nil {
					e.sendSDKError(err, sender)
					return false
				}
				cqReq.Output = &out
			}
			if opts.ScanConsistency != nil {
				sc := opts.ScanConsistency.String()
				cqReq.ScanConsistency = &sc
			}
			if opts.ConsistentWith != nil {
				cqReq.ConsistentWith = mutationTokens(opts.ConsistentWith)
			}
			cqReq.ScanWaitMillis = opts.ScanWaitMillis
			cqReq.UseReplica = opts.UseReplica
			cqReq.ClientContextId = opts.ClientContextId
			cqReq.Metrics = opts.Metrics
			cqReq.Profile = opts.Profile
			cqReq.TimeoutMillis = opts.TimeoutMillis
			if len(opts.RawParameters) > 0 {
				cqReq.RawParameters = opts.RawParameters
			}
		}
		req = phpbackend.ExecuteRequest{
			Op:             "conversational_query_chat_ask",
			ContentAs:      contentAsToString(op.Ask.ContentAs),
			Conversational: cqReq,
			ParentSpanId:   parentSpanID,
		}
		shaper = conversationalQueryResult

	case *conversationalquery.ChatCommand_Pause:
		cqReq := &phpbackend.ConversationalRequest{ChatState: wireState}
		var parentSpanID *string
		if opts := op.Pause.Options; opts != nil {
			parentSpanID = opts.ParentSpanId
			cqReq.Summarize = opts.Summarize
			cqReq.TimeoutMillis = opts.TimeoutMillis
		}
		req = phpbackend.ExecuteRequest{
			Op:             "conversational_query_chat_pause",
			Conversational: cqReq,
			ParentSpanId:   parentSpanID,
		}
		shaper = conversationalMetaDataResult

	case *conversationalquery.ChatCommand_Resume:
		cqReq := &phpbackend.ConversationalRequest{ChatState: wireState}
		var parentSpanID *string
		if opts := op.Resume.Options; opts != nil {
			parentSpanID = opts.ParentSpanId
			cqReq.TimeoutMillis = opts.TimeoutMillis
		}
		req = phpbackend.ExecuteRequest{
			Op:             "conversational_query_chat_resume",
			Conversational: cqReq,
			ParentSpanId:   parentSpanID,
		}
		shaper = conversationalMetaDataResult

	case *conversationalquery.ChatCommand_End:
		cqReq := &phpbackend.ConversationalRequest{ChatState: wireState}
		var parentSpanID *string
		if opts := op.End.Options; opts != nil {
			parentSpanID = opts.ParentSpanId
			cqReq.TimeoutMillis = opts.TimeoutMillis
		}
		req = phpbackend.ExecuteRequest{
			Op:             "conversational_query_chat_end",
			Conversational: cqReq,
			ParentSpanId:   parentSpanID,
		}
		shaper = conversationalMetaDataResult

	case *conversationalquery.ChatCommand_Handle:
		isReadOnly = true
		req = phpbackend.ExecuteRequest{
			Op:             "conversational_query_chat_handle",
			Conversational: &phpbackend.ConversationalRequest{ChatState: wireState},
		}
		shaper = conversationalHandleResult

	default:
		e.sendUnimplemented(fmt.Sprintf("conversational_query chat %T", op), sender)
		return false
	}

	req.Connection = e.connection
	parentCtx, err := e.resolveParentSpan(&req, req.ParentSpanId)
	if err != nil {
		e.sendSDKError(err, sender)
		return false
	}
	result := &run.Result{Initiated: timestamppb.Now()}

	resp, err := e.phpClient.Execute(req)
	if err != nil {
		e.sendSDKError(err, sender)
		return false
	}

	e.replayObservability(parentCtx, resp)

	// Persist handle updates even on failure (for example, resume timeout or pause failure),
	// skipping read-only handle() calls and stale responses whose base snapshot changed.
	if !isReadOnly && resp.Conversational != nil {
		if resp.Conversational.HandleJson != nil {
			e.chats.UpdateHandle(cmd.ChatRef, state.HandleJSON, *resp.Conversational.HandleJson)
		}
		if resp.Conversational.Closed {
			e.chats.MarkClosed(cmd.ChatRef)
		}
	}

	if !resp.OK {
		e.sendPHPException(resp, result, sender)
		return false
	}

	result.ElapsedNanos = resp.ElapsedNanos
	return e.finishConversational(resp, result, shaper, returnResult, sender)
}

func (e *Executor) finishConversational(resp *phpbackend.ExecuteResponse, result *run.Result,
	shaper resultShaper, returnResult bool, sender sender.ResultSender) bool {

	if returnResult {
		sdkResult, err := shaper(resp)
		if err != nil {
			e.sendSDKError(err, sender)
			return false
		}
		result.Result = &run.Result_Sdk{Sdk: sdkResult}
	} else {
		result.Result = e.makeSuccessResult()
	}

	sender.Send(result)
	return true
}

func conversationalKeyspaces(cols []*shared.Collection) []phpbackend.ConversationalKeyspace {
	out := make([]phpbackend.ConversationalKeyspace, 0, len(cols))
	for _, c := range cols {
		out = append(out, phpbackend.ConversationalKeyspace{
			BucketName:     c.BucketName,
			ScopeName:      c.ScopeName,
			CollectionName: c.CollectionName,
		})
	}
	return out
}

func conversationalModelOptions(model *conversationalquery.ModelOptions) *phpbackend.ConversationalModelOptions {
	out := &phpbackend.ConversationalModelOptions{
		Provider:         model.Provider,
		Name:             model.Name,
		Endpoint:         model.Endpoint,
		OutputTokenLimit: model.OutputTokenLimit,
		Moderation:       model.Moderation,
	}
	if len(model.Raw) > 0 {
		out.Raw = model.Raw
	}
	return out
}

func conversationalModelCredential(cred *conversationalquery.ModelCredential) (*phpbackend.ConversationalModelCredential, error) {
	switch c := cred.Credential.(type) {
	case *conversationalquery.ModelCredential_Capella:
		return &phpbackend.ConversationalModelCredential{
			Type:           "capella",
			Email:          c.Capella.Email,
			Password:       c.Capella.Password,
			OrganizationId: c.Capella.OrganizationId,
		}, nil
	case *conversationalquery.ModelCredential_CredentialStore:
		return &phpbackend.ConversationalModelCredential{
			Type:           "credentialStore",
			CredentialName: c.CredentialStore,
		}, nil
	case *conversationalquery.ModelCredential_ApiKey:
		return &phpbackend.ConversationalModelCredential{
			Type: "apiKey",
			Key:  c.ApiKey,
		}, nil
	default:
		return nil, errors.New("ModelCredential sets no credential")
	}
}

func conversationalOutput(output conversationalquery.ConversationalQueryOutput) (string, error) {
	switch output {
	case conversationalquery.ConversationalQueryOutput_SQLPP:
		return "sqlpp", nil
	case conversationalquery.ConversationalQueryOutput_FTS_SQLPP:
		return "ftsSqlpp", nil
	case conversationalquery.ConversationalQueryOutput_JS_UDF:
		return "jsUdf", nil
	default:
		return "", fmt.Errorf("unknown ConversationalQueryOutput %v", output)
	}
}

func conversationalHandleResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	if resp.Conversational == nil || resp.Conversational.HandleJson == nil {
		return nil, errors.New("php backend did not return handleJson")
	}
	return &sdk.Result{
		Result: &sdk.Result_ConversationalQueryResult{
			ConversationalQueryResult: &conversationalquery.Result{
				Result: &conversationalquery.Result_HandleJson{
					HandleJson: *resp.Conversational.HandleJson,
				},
			},
		},
	}, nil
}

func conversationalMetaDataResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	if resp.Conversational == nil || resp.Conversational.MetaData == nil {
		return nil, errors.New("php backend did not return conversational metaData")
	}
	return &sdk.Result{
		Result: &sdk.Result_ConversationalQueryResult{
			ConversationalQueryResult: &conversationalquery.Result{
				Result: &conversationalquery.Result_MetaData{
					MetaData: toProtoConversationalMetaData(resp.Conversational.MetaData),
				},
			},
		},
	}, nil
}

func conversationalQueryResult(resp *phpbackend.ExecuteResponse) (*sdk.Result, error) {
	if resp.Conversational == nil || resp.Conversational.QueryResult == nil {
		return nil, errors.New("php backend did not return conversational queryResult")
	}
	qr := resp.Conversational.QueryResult
	rows := make([]*shared.ContentTypes, 0, len(qr.Rows))
	for i := range qr.Rows {
		ct, err := contentPayloadToContentTypes(&qr.Rows[i])
		if err != nil {
			return nil, err
		}
		rows = append(rows, ct)
	}
	pb := &conversationalquery.ConversationalQueryResult{
		Content:            rows,
		GeneratedStatement: qr.GeneratedStatement,
		MetaData:           toProtoConversationalMetaData(&qr.MetaData),
	}
	return &sdk.Result{
		Result: &sdk.Result_ConversationalQueryResult{
			ConversationalQueryResult: &conversationalquery.Result{
				Result: &conversationalquery.Result_QueryResult{
					QueryResult: pb,
				},
			},
		},
	}, nil
}

func toProtoConversationalMetaData(meta *phpbackend.ConversationalMetaData) *conversationalquery.ConversationalQueryMetaData {
	pb := &conversationalquery.ConversationalQueryMetaData{
		RequestId:                  meta.RequestId,
		ClientContextId:            meta.ClientContextId,
		Status:                     toProtoQueryStatus(meta.Status),
		GeneratedStatementExecuted: meta.GeneratedStatementExecuted,
	}
	if len(meta.Warnings) > 0 {
		pb.Warnings = make([]*sdkQuery.QueryWarning, 0, len(meta.Warnings))
		for _, w := range meta.Warnings {
			pb.Warnings = append(pb.Warnings, &sdkQuery.QueryWarning{
				Code:    w.Code,
				Message: w.Message,
			})
		}
	}
	if meta.Metrics != nil {
		pb.Metrics = &sdkQuery.QueryMetrics{
			ElapsedTime:   durationpb.New(time.Duration(meta.Metrics.ElapsedTimeMillis) * time.Millisecond),
			ExecutionTime: durationpb.New(time.Duration(meta.Metrics.ExecutionTimeMillis) * time.Millisecond),
			SortCount:     meta.Metrics.SortCount,
			ResultCount:   meta.Metrics.ResultCount,
			ResultSize:    meta.Metrics.ResultSize,
			MutationCount: meta.Metrics.MutationCount,
			ErrorCount:    meta.Metrics.ErrorCount,
			WarningCount:  meta.Metrics.WarningCount,
		}
	}
	if meta.Profile != nil {
		pb.Profile = []byte(*meta.Profile)
	}
	if meta.RequestTokens != nil {
		pb.RequestTokens = toProtoTokenUsage(meta.RequestTokens)
	}
	if meta.ChatTokens != nil {
		pb.ChatTokens = toProtoTokenUsage(meta.ChatTokens)
	}
	if meta.NaturalLanguageProcessingTime != nil {
		pb.NaturalLanguageProcessingTime = durationpb.New(time.Duration(*meta.NaturalLanguageProcessingTime) * time.Millisecond)
	}
	return pb
}

func toProtoTokenUsage(u *phpbackend.ConversationalTokenUsage) *conversationalquery.TokenUsage {
	return &conversationalquery.TokenUsage{
		PromptTokens:     u.PromptTokens,
		CompletionTokens: u.CompletionTokens,
		TotalTokens:      u.TotalTokens,
	}
}

func toProtoQueryStatus(status string) sdkQuery.QueryStatus {
	if val, ok := sdkQuery.QueryStatus_value[strings.ToUpper(status)]; ok {
		return sdkQuery.QueryStatus(val)
	}
	return sdkQuery.QueryStatus_UNKNOWN
}
