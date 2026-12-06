module;
#include "lua_headers.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <utility>
#include <vector>

module mediaplayer.visualization;
import mediaplayer.domain;

namespace mp::visualization {
namespace dom = mp::domain;

namespace {

struct AllocState { std::size_t used = 0, limit = 0; };

/// Контракт lua_Alloc: при ptr==NULL osize — ТЕГ ТИПА, а не размер (мануал Lua, §4.8).
void* limitedAlloc(void* ud, void* ptr, std::size_t osize, std::size_t nsize) {
  auto* st = static_cast<AllocState*>(ud);
  const std::size_t realosize = ptr ? osize : 0;
  if (nsize == 0) {
    st->used -= realosize;
    std::free(ptr);
    return nullptr;
  }
  if (st->used - realosize + nsize > st->limit) return nullptr;
  void* p = std::realloc(ptr, nsize);
  if (p) st->used = st->used - realosize + nsize;
  return p;
}

struct HookState {
  long long budget = 0, executed = 0;
  std::chrono::steady_clock::time_point start;
  int wallMs = 0;
  std::string* printBuf = nullptr;
};
HookState* hookOf(lua_State* L) { return *static_cast<HookState**>(lua_getextraspace(L)); }

void budgetHook(lua_State* L, lua_Debug*) {
  auto* h = hookOf(L);
  h->executed += 1000;
  const auto wall = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::steady_clock::now() - h->start).count();
  if (h->executed > h->budget) luaL_error(L, "instruction budget exceeded");
  if (wall > h->wallMs) luaL_error(L, "time budget exceeded");
}

int sandboxPrint(lua_State* L) {
  auto* h = hookOf(L);
  const int n = lua_gettop(L);
  for (int i = 1; i <= n && h->printBuf->size() < 8192; ++i) {
    const char* s = lua_tostring(L, i);
    *h->printBuf += s ? s : lua_typename(L, lua_type(L, i));
    *h->printBuf += '\t';
  }
  *h->printBuf += '\n';
  return 0;
}

int sandboxLoad(lua_State* L) {
  const int nargs = lua_gettop(L);
  lua_pushvalue(L, lua_upvalueindex(1));
  lua_pushvalue(L, 1);
  if (lua_isnoneornil(L, 2)) lua_pushliteral(L, "=(load)"); else lua_pushvalue(L, 2);
  lua_pushliteral(L, "t");
  lua_pushvalue(L, 4);
  lua_call(L, 4, LUA_MULTRET);
  return lua_gettop(L) - nargs;
}

double numField(lua_State* L, int idx, const char* key, double def = 0) {
  lua_getfield(L, idx, key);
  int ok = 0;
  const double v = lua_tonumberx(L, -1, &ok);
  lua_pop(L, 1);
  return ok && std::isfinite(v) ? v : def;
}
std::uint32_t colorField(lua_State* L, int idx) {
  const double c = numField(L, idx, "color", 0xFFFFFFFFu);
  return std::uint32_t(std::clamp(c, 0.0, 4294967295.0));
}

// Ключи в registry: rawgetp/rawsetp не аллоцируют -> безопасны вне pcall.
char kDrawKey;
char kCheckKey;

struct DrawCtx { const VizInput* in; DrawList* out; };

/// Выполняется ТОЛЬКО внутри lua_pcall. Все C++-объекты с деструкторами
/// живут во внешнем кадре callDraw, поэтому longjmp не пропускает их очистку.
int drawTrampoline(lua_State* L) {
  auto* ctx = static_cast<DrawCtx*>(lua_touserdata(L, 1));
  const VizInput& in = *ctx->in;

  lua_getglobal(L, "draw");
  if (!lua_isfunction(L, -1)) luaL_error(L, "draw is not a function");

  lua_createtable(L, 0, 9);
  const auto setNum = [&](const char* k, double v) {
    lua_pushnumber(L, v); lua_setfield(L, -2, k);
  };
  setNum("time", in.time); setNum("duration", in.duration); setNum("level", in.level);
  setNum("width", in.width); setNum("height", in.height);
  lua_pushboolean(L, in.playing); lua_setfield(L, -2, "playing");
  const auto setArr = [&](const char* k, std::span<const float> arr) {
    lua_createtable(L, int(arr.size()), 0);
    for (std::size_t i = 0; i < arr.size(); ++i) {
      lua_pushnumber(L, arr[i]);
      lua_rawseti(L, -2, lua_Integer(i + 1));
    }
    lua_setfield(L, -2, k);
  };
  setArr("waveform", in.waveform);
  setArr("spectrum", in.spectrum);

  lua_call(L, 1, 1); // ошибка скрипта -> longjmp -> внешний pcall
  if (!lua_istable(L, -1)) luaL_error(L, "draw() must return a table");

  const lua_Integer n = std::min<lua_Integer>(luaL_len(L, -1), lua_Integer(DrawList::kMaxCmds));
  for (lua_Integer i = 1; i <= n; ++i) {
    lua_rawgeti(L, -1, i);
    if (!lua_istable(L, -1)) { lua_pop(L, 1); continue; }
    const int t = lua_gettop(L);
    lua_getfield(L, t, "cmd");
    const char* cmd = lua_tostring(L, -1) ? lua_tostring(L, -1) : "";
    lua_pop(L, 1);
    if (ctx->out->cmds.size() >= DrawList::kMaxCmds) { lua_pop(L, 1); break; }

    ctx->out->cmds.emplace_back();
    DrawCmd& c = ctx->out->cmds.back();
    c.rgba = colorField(L, t);
    if (std::strcmp(cmd, "rect") == 0) {
      c.kind = DrawCmd::Kind::Rect;
      c.a = numField(L, t, "x"); c.b = numField(L, t, "y");
      c.c = numField(L, t, "w"); c.d = numField(L, t, "h");
    } else if (std::strcmp(cmd, "ellipse") == 0) {
      c.kind = DrawCmd::Kind::Ellipse;
      c.a = numField(L, t, "x"); c.b = numField(L, t, "y");
      c.c = numField(L, t, "w"); c.d = numField(L, t, "h");
    } else if (std::strcmp(cmd, "line") == 0) {
      c.kind = DrawCmd::Kind::Line;
      c.a = numField(L, t, "x1"); c.b = numField(L, t, "y1");
      c.c = numField(L, t, "x2"); c.d = numField(L, t, "y2");
    } else if (std::strcmp(cmd, "poly") == 0) {
      c.kind = DrawCmd::Kind::Polyline;
      lua_getfield(L, t, "pts");
      if (lua_istable(L, -1)) {
        const lua_Integer pn = std::min<lua_Integer>(luaL_len(L, -1), 8192);
        for (lua_Integer j = 1; j <= pn; ++j) {
          lua_rawgeti(L, -1, j);
          int ok = 0;
          const double v = lua_tonumberx(L, -1, &ok);
          lua_pop(L, 1);
          c.pts.push_back(ok && std::isfinite(v) ? v : 0.0);
        }
      }
      lua_pop(L, 1);
    } else {
      ctx->out->cmds.pop_back();
      lua_pop(L, 1);
      continue;
    }
    lua_pop(L, 1);
  }
  lua_pop(L, 1);
  return 0;
}

int checkDraw(lua_State* L) {
  lua_getglobal(L, "draw");
  const int ok = lua_isfunction(L, -1);
  lua_pop(L, 1);
  if (!ok) luaL_error(L, "script must define function draw(input)");
  return 0;
}

/// Вся инициализация под защитой: при жёстком лимите памяти openlibs может
/// не поместиться — ошибка обязана вернуться в хост, а не уронить процесс.
int setupSandbox(lua_State* L) {
  luaL_openlibs(L);
  for (const char* g : {"io", "os", "package", "debug", "dofile", "loadfile"}) {
    lua_pushnil(L);
    lua_setglobal(L, g);
  }
  lua_getglobal(L, "string");
  lua_pushnil(L); lua_setfield(L, -2, "dump");
  lua_pop(L, 1);
  lua_getglobal(L, "load");
  lua_pushcclosure(L, &sandboxLoad, 1);
  lua_setglobal(L, "load");
  lua_pushcfunction(L, &sandboxPrint);
  lua_setglobal(L, "print");
  lua_pushcfunction(L, &drawTrampoline);
  lua_rawsetp(L, LUA_REGISTRYINDEX, &kDrawKey);
  lua_pushcfunction(L, &checkDraw);
  lua_rawsetp(L, LUA_REGISTRYINDEX, &kCheckKey);
  return 0;
}
} // namespace

struct LuaSandbox::Impl {
  LuaLimits limits;
  AllocState alloc;
  HookState hook;
  std::string printBuf;
  lua_State* L = nullptr;
  bool setupOk = false;
  bool loaded = false;
};

LuaSandbox::LuaSandbox(LuaLimits limits) : impl_(new Impl) {
  impl_->limits = limits;
  impl_->alloc.limit = limits.memoryBytes;
  impl_->hook.budget = limits.instructions;
  impl_->hook.wallMs = limits.wallMs;
  impl_->hook.printBuf = &impl_->printBuf;
#if LUA_VERSION_NUM >= 505
  impl_->L = lua_newstate(&limitedAlloc, &impl_->alloc, 0);
#else
  impl_->L = lua_newstate(&limitedAlloc, &impl_->alloc);
#endif
  if (!impl_->L) return;
  lua_State* L = impl_->L;
  *static_cast<HookState**>(lua_getextraspace(L)) = &impl_->hook;
  lua_pushcfunction(L, &setupSandbox);
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    lua_pop(L, 1);
    lua_close(L);
    impl_->L = nullptr;
    return;
  }
  impl_->setupOk = true;
  lua_sethook(L, &budgetHook, LUA_MASKCOUNT, 1000);
}

LuaSandbox::~LuaSandbox() {
  if (impl_->L) lua_close(impl_->L);
  delete impl_;
}

std::string LuaSandbox::capturedPrint() const { return impl_->printBuf; }

dom::Result<void> LuaSandbox::load(const std::string& script) {
  if (!impl_->L || !impl_->setupOk)
    return dom::fail<void>(dom::ErrorCode::Lua, "sandbox init failed (memory limit)");
  if (!script.empty() && script[0] == '\x1b')
    return dom::fail<void>(dom::ErrorCode::Lua, "binary chunks are forbidden");
  lua_State* L = impl_->L;
  impl_->hook.executed = 0;
  impl_->hook.start = std::chrono::steady_clock::now();
  if (luaL_loadbufferx(L, script.data(), script.size(), "visualization", "t") != LUA_OK) {
    std::string err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "compile error";
    lua_pop(L, 1);
    return dom::fail<void>(dom::ErrorCode::Lua, err);
  }
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    std::string err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "runtime error";
    lua_pop(L, 1);
    return dom::fail<void>(dom::ErrorCode::Lua, err);
  }
  lua_rawgetp(L, LUA_REGISTRYINDEX, &kCheckKey);
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    std::string err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "no draw()";
    lua_pop(L, 1);
    return dom::fail<void>(dom::ErrorCode::Lua, err);
  }
  impl_->loaded = true;
  return {};
}

dom::Result<DrawList> LuaSandbox::callDraw(const VizInput& in) {
  if (!impl_->loaded) return dom::fail<DrawList>(dom::ErrorCode::Lua, "no script loaded");
  lua_State* L = impl_->L;
  impl_->hook.executed = 0;
  impl_->hook.start = std::chrono::steady_clock::now();

  DrawList out;                 // живут во внешнем кадре -> longjmp их не пропускает
  DrawCtx ctx{&in, &out};
  lua_rawgetp(L, LUA_REGISTRYINDEX, &kDrawKey); // без аллокации
  lua_pushlightuserdata(L, &ctx);
  if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
    std::string err = lua_tostring(L, -1) ? lua_tostring(L, -1) : "draw() error";
    lua_pop(L, 1);
    return dom::fail<DrawList>(dom::ErrorCode::Lua, err);
  }
  lua_gc(L, LUA_GCSTEP, 200); // держим память скрипта ограниченной
  return out;
}
} // namespace mp::visualization