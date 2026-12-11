// Package connections maps ClusterConnectionId to the params re-sent on every backend request.
package connections

import (
	"fmt"
	"sync"

	"github.com/couchbaselabs/transactions-fit-performer/observability"
	"github.com/couchbaselabs/transactions-fit-performer/phpbackend"
)

// ChatState holds the serializable state of a Conversational Query chat across stateless PHP requests.
type ChatState struct {
	HandleJSON string
	Model      *phpbackend.ConversationalModelOptions
	Credential *phpbackend.ConversationalModelCredential
	Closed     bool
}

// ChatStore tracks active chats per cluster connection keyed by chat_ref.
type ChatStore struct {
	lock  sync.Mutex
	chats map[string]*ChatState
}

func NewChatStore() *ChatStore {
	return &ChatStore{
		chats: make(map[string]*ChatState),
	}
}

func (s *ChatStore) Put(ref string, state ChatState) {
	s.lock.Lock()
	defer s.lock.Unlock()

	copyState := state
	s.chats[ref] = &copyState
}

func (s *ChatStore) Get(ref string) (ChatState, error) {
	s.lock.Lock()
	defer s.lock.Unlock()

	state, ok := s.chats[ref]
	if !ok {
		return ChatState{}, fmt.Errorf("no conversational chat registered for chat_ref %q", ref)
	}
	return *state, nil
}

func (s *ChatStore) UpdateHandle(ref string, expectedHandleJSON string, newHandleJSON string) {
	if newHandleJSON == expectedHandleJSON {
		return
	}
	s.lock.Lock()
	defer s.lock.Unlock()

	if state, ok := s.chats[ref]; ok && state.HandleJSON == expectedHandleJSON {
		state.HandleJSON = newHandleJSON
	}
}

func (s *ChatStore) MarkClosed(ref string) {
	s.lock.Lock()
	defer s.lock.Unlock()

	if state, ok := s.chats[ref]; ok {
		state.Closed = true
	}
}

type Registry struct {
	lock  sync.Mutex
	conns map[string]phpbackend.ConnectionParams
	chats map[string]*ChatStore
	obs   map[string]*observability.Provider
}

func NewRegistry() *Registry {
	return &Registry{
		conns: make(map[string]phpbackend.ConnectionParams),
		chats: make(map[string]*ChatStore),
		obs:   make(map[string]*observability.Provider),
	}
}

func (r *Registry) Add(id string, params phpbackend.ConnectionParams, obs *observability.Provider) int {
	r.lock.Lock()
	defer r.lock.Unlock()

	r.conns[id] = params
	r.chats[id] = NewChatStore()
	if obs != nil {
		r.obs[id] = obs
	} else {
		delete(r.obs, id)
	}
	return len(r.conns)
}

func (r *Registry) Get(id string) (phpbackend.ConnectionParams, error) {
	r.lock.Lock()
	defer r.lock.Unlock()

	params, ok := r.conns[id]
	if !ok {
		return phpbackend.ConnectionParams{}, fmt.Errorf("connection not known for %s", id)
	}
	return params, nil
}

func (r *Registry) ChatStore(id string) (*ChatStore, error) {
	r.lock.Lock()
	defer r.lock.Unlock()

	store, ok := r.chats[id]
	if !ok {
		return nil, fmt.Errorf("connection not known for %s", id)
	}
	return store, nil
}

func (r *Registry) Observability(id string) *observability.Provider {
	r.lock.Lock()
	defer r.lock.Unlock()

	return r.obs[id]
}

func (r *Registry) Remove(id string) (int, *observability.Provider) {
	r.lock.Lock()
	defer r.lock.Unlock()

	obs := r.obs[id]
	delete(r.conns, id)
	delete(r.chats, id)
	delete(r.obs, id)
	return len(r.conns), obs
}

// All returns a copy.
func (r *Registry) All() map[string]phpbackend.ConnectionParams {
	r.lock.Lock()
	defer r.lock.Unlock()

	out := make(map[string]phpbackend.ConnectionParams, len(r.conns))
	for k, v := range r.conns {
		out[k] = v
	}
	return out
}
