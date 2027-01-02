# Pergyra Programming Language
#
# Copyright (c) 2025 Pergyra Language Project
# All rights reserved.
#
# Redistribution and use in source and binary forms, with or without
# modification, are permitted provided that the following conditions
# are met:
# 1. Redistributions of source code must retain the above copyright
#    notice, this list of conditions and the following disclaimer.
# 2. Redistributions in binary form must reproduce the above copyright
#    notice, this list of conditions and the following disclaimer in the
#    documentation and/or other materials provided with the distribution.
# 3. Neither the name of the Pergyra Language Project nor the names of
#    its contributors may be used to endorse or promote products derived
#    from this software without specific prior written permission.
#
# THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
# AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
# IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
# ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
# LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
# CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
# SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
# INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
# CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
# ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
# POSSIBILITY OF SUCH DAMAGE.

ifneq ($(or $(filter Windows_NT,$(OS)),$(MSYSTEM)),)
# Prefer the active MSYS2 bash when a MinGW/MSYS2 toolchain is driving the
# build. Git Bash can run POSIX shell scripts, but it is not the same runtime
# boundary as MSYS2 MinGW and can strip compiler-definition quotes before gcc
# sees them. Git Bash remains a fallback for local direct targets, but
# ci-windows fail-fasts unless it sees the MSYS2 runtime boundary.
PGY_WINDOWS_MSYS_BASH_CANDIDATES := \
    /usr/bin/bash.exe \
    /usr/bin/bash \
    C:/msys64/usr/bin/bash.exe \
    C:/msys64/usr/bin/bash
PGY_WINDOWS_GIT_BASH_CANDIDATES := \
    C:/Progra~1/Git/bin/bash.exe \
    C:/Progra~2/Git/bin/bash.exe \
    C:/Progra~1/Git/usr/bin/bash.exe \
    C:/Progra~2/Git/usr/bin/bash.exe
PGY_WINDOWS_BASH := $(firstword $(wildcard $(PGY_WINDOWS_MSYS_BASH_CANDIDATES) $(PGY_WINDOWS_GIT_BASH_CANDIDATES)))
ifneq ($(PGY_WINDOWS_BASH),)
BASH := $(PGY_WINDOWS_BASH)
SHELL := $(BASH)
endif
PGY_WINDOWS_BASH_IS_MSYS := $(if $(filter $(PGY_WINDOWS_MSYS_BASH_CANDIDATES),$(PGY_WINDOWS_BASH)),1,0)
endif

CC      = gcc
CC_DUMP_MACHINE := $(shell $(CC) -dumpmachine 2>/dev/null || echo unknown)
CC_MACHINE := $(CC_DUMP_MACHINE)
ifneq ($(findstring darwin,$(CC_DUMP_MACHINE)),)
OPENMP_FLAGS =
THREAD_LINK_LIB =
PLATFORM_CFLAGS = -D_DARWIN_C_SOURCE -D_XOPEN_SOURCE=700
PLATFORM_CFLAGS += -Wno-deprecated-declarations
else ifeq ($(or $(findstring mingw,$(CC_DUMP_MACHINE)),$(MSYSTEM)),)
OPENMP_FLAGS = -fopenmp
THREAD_LINK_LIB = -lpthread
PLATFORM_CFLAGS = -D_POSIX_C_SOURCE=200809L -D_XOPEN_SOURCE=700 -D_DEFAULT_SOURCE
else
OPENMP_FLAGS =
THREAD_LINK_LIB = -lwinpthread
# MinGW gcc links the MSVCRT printf by default, which rejects the C99
# %zu / %ju / %jd / %td specifiers. Defining __USE_MINGW_ANSI_STDIO=1
# routes printf/fprintf/sprintf/snprintf through MinGW's C99-conformant
# __mingw_vfprintf wrapper so diagnostic messages (e.g. "expects %zu
# argument(s), got %zu") print correctly and -Wformat validation passes.
# This is MinGW's own documented opt-in - no effect on Linux/macOS.
PLATFORM_CFLAGS = -D__USE_MINGW_ANSI_STDIO=1
endif
# Auto-enable PGY_ZONE_THREADSAFE on hosted systems. The default Pergyra
# build uses a threaded runtime (parallel/spawn/channel), so the rwlock
# macros need to be real, not no-ops.
#
# - Linux / MinGW: detected via the non-empty THREAD_LINK_LIB.
# - macOS:         pthread is in libSystem, so THREAD_LINK_LIB is empty
#                  yet threading is still active; gate on darwin too.
#
# The atomic generation counter (in pgy_runtime_zone_sync_abi.h)
# is the minimum safety net; the rwlock becomes the structural lock for
# the rest of the zone state.
#
# Embedded / explicit single-threaded targets can override with
#   make PGY_ZONE_THREADSAFE=0
# which suppresses the define. Otherwise we always set it.
PGY_ZONE_THREADSAFE ?= 1
ifeq ($(PGY_ZONE_THREADSAFE),1)
ifneq ($(strip $(THREAD_LINK_LIB)),)
PLATFORM_CFLAGS += -DPGY_ZONE_THREADSAFE
else ifneq ($(findstring darwin,$(CC_DUMP_MACHINE)),)
PLATFORM_CFLAGS += -DPGY_ZONE_THREADSAFE
endif
endif
TMPDIR ?= /tmp
export TMPDIR
TMPDIR_CI := $(subst \,/,$(TMPDIR))
PGY_DEBUG_SYMBOLS ?= 0
PGY_DEV_COMPILER_JOBS ?= 1
CFLAGS  = -Wall -Wextra -Werror=implicit-function-declaration -Werror=implicit-int -std=c11 -O2 $(OPENMP_FLAGS) $(PLATFORM_CFLAGS) -I$(SRC_DIR)
ifeq ($(PGY_DEBUG_SYMBOLS),1)
CFLAGS += -g
endif

# Sanitizer build (WO-SEC-2). `SANITIZE=1` compiles and links the whole tree
# with ASan+UBSan; the link recipes reuse CFLAGS, so the runtimes come along.
# -fno-sanitize-recover makes a UBSan hit abort instead of printing and
# carrying on -- a gate that keeps going after finding UB is not a gate.
# Always pair with a separate BUILD_DIR/BIN_DIR (see the test-asan target):
# make cannot tell a sanitized object from a release one, and mixing them
# produces a binary that links but does not detect.
SANITIZE ?= 0
PGY_SANITIZERS ?= address,undefined
ifneq ($(filter-out 0,$(SANITIZE)),)
CFLAGS += -fsanitize=$(PGY_SANITIZERS) -fno-sanitize-recover=all \
          -fno-omit-frame-pointer -g -O1
endif

DEPFLAGS = -MMD -MP -MT $@
ASMFLAGS = -f elf64
NASM    := $(shell command -v nasm 2>/dev/null)
ENABLE_ASM_FASTPATH ?= 0
CI_LINUX_CC := $(or $(shell command -v cc 2>/dev/null),$(shell command -v gcc 2>/dev/null),gcc)
CI_WINDOWS_CROSS_CC := $(shell command -v x86_64-w64-mingw32-gcc 2>/dev/null)
CI_WINDOWS_CC := $(if $(MSYSTEM),$(CC),$(or $(CI_WINDOWS_CROSS_CC),$(CC)))
CI_WINDOWS_CC_MACHINE := $(shell $(CI_WINDOWS_CC) -dumpmachine 2>/dev/null || echo unknown)
CI_WINDOWS_RUNNABLE := $(if $(and $(MSYSTEM),$(filter 1,$(PGY_WINDOWS_BASH_IS_MSYS))),1,0)
CI_LINUX_BUILD_DIR := $(TMPDIR_CI)/pgy-ci-linux-build
CI_LINUX_BIN_DIR   := $(TMPDIR_CI)/pgy-ci-linux-bin
CI_WINDOWS_BUILD_DIR := $(TMPDIR_CI)/pgy-ci-windows-build
CI_WINDOWS_BIN_DIR   := $(TMPDIR_CI)/pgy-ci-windows-bin
# CI #391 follow-up: under MSYS2/UCRT64 with gcc 16.1.0, putting an MSYS path
# (e.g. /tmp/...) into the link response file makes the native ld.exe fail to
# locate the .o files compiled to the same MSYS path -- gcc converts the path
# for its own write but ld does not auto-convert when reading the .rsp. Force
# CI_WINDOWS_BUILD_DIR / CI_WINDOWS_BIN_DIR to the cygpath -m mixed form
# (Windows native drive letter with forward slashes) so the .rsp content is
# already native and ld picks the files up regardless of MSYS path handling.
ifneq ($(MSYSTEM),)
CI_WINDOWS_BUILD_DIR := $(shell cygpath -m "$(CI_WINDOWS_BUILD_DIR)" 2>/dev/null)
CI_WINDOWS_BIN_DIR   := $(shell cygpath -m "$(CI_WINDOWS_BIN_DIR)" 2>/dev/null)
endif
CI_MACOS_CC := $(or $(shell command -v cc 2>/dev/null),$(CC))
CI_MACOS_BUILD_DIR := $(TMPDIR_CI)/pgy-ci-macos-build
CI_MACOS_BIN_DIR   := $(TMPDIR_CI)/pgy-ci-macos-bin
PGY_BACKEND_COMPARE_SHARD_TOTAL ?= 0
PGY_BACKEND_COMPARE_SHARD_INDEX ?= 0
PGY_BACKEND_COMPARE_PRECHECK ?= 1
PGY_BACKEND_COMPARE_JOBS ?= auto
PGY_BACKEND_COMPARE_CASES ?=
PGY_BACKEND_COMPARE_START_INDEX ?= 0
PGY_BACKEND_COMPARE_MAX_CASES ?= 0
CI_BACKEND_COMPARE_SHARD_TOTAL ?= 20
CI_BACKEND_COMPARE_SHARD_INDEX ?= 0
ifeq ($(strip $(BASH)),)
BASH := $(shell command -v bash 2>/dev/null)
endif
ifeq ($(strip $(BASH)),)
BASH := bash
endif
ifeq ($(strip $(SHELL)),)
SHELL := $(BASH)
endif
pgy_mkdir_p = $(BASH) -c "mkdir -p $(1)"
pgy_touch_ref = $(BASH) -c "touch -c -r $(1) $(2)"
LLVM_CONFIG := $(shell command -v llvm-config 2>/dev/null || command -v llvm-config-20 2>/dev/null || command -v llvm-config-19 2>/dev/null || command -v llvm-config-18 2>/dev/null || command -v llvm-config-17 2>/dev/null || command -v llvm-config-16 2>/dev/null || command -v llvm-config-15 2>/dev/null)
WINDOWS_LLVM_READY := $(shell if [ -n "$(LLVM_CONFIG)" ] && "$(LLVM_CONFIG)" --libs core >/dev/null 2>&1; then echo 1; else echo 0; fi)
LLD := $(shell command -v ld.lld 2>/dev/null || command -v lld 2>/dev/null)
PROJECT_ROOT := $(CURDIR)
PROJECT_ROOT_SLASH := $(subst \,/,$(PROJECT_ROOT))
CFLAGS  += -DPGY_PROJECT_ROOT=\"$(PROJECT_ROOT)\"
CFLAGS  += -DPGY_SRC_DIR=\"$(PROJECT_ROOT)/src\"
CFLAGS  += -DPGY_RUNTIME_DIR=\"$(PROJECT_ROOT)/src/runtime\"
CFLAGS  += -DPGY_RUNTIME_LIB_C=\"$(PROJECT_ROOT)/src/runtime/pgy_runtime_lib.c\"
# Permanent wiring for the LLVM runtime-bitcode inliner: point the backend at the
# committed runtime bitcode so `--backend=llvm` folds runtime primitives
# (Substring, ...) by default, closing the ~1.7x gap vs the C backend (measured
# 1.67x -> 0.86x on the self-hosted lexer). A missing/stale .bc is a silent
# no-op (back to external calls); PGY_RUNTIME_BC (env) overrides this path for a
# relocated binary. Regenerate with scripts/build_runtime_bc.sh.
CFLAGS  += -DPGY_RUNTIME_LIB_BC=\"$(PROJECT_ROOT)/src/runtime/pgy_runtime_lib.bc\"
LLVM_MONOLITHIC_SONAME := $(firstword $(wildcard /usr/lib/llvm-*/lib/libLLVM.so.1 /usr/lib/llvm-*/lib/libLLVM.so.* /usr/lib/x86_64-linux-gnu/libLLVM.so.* /usr/lib/x86_64-linux-gnu/libLLVM-*.so /lib/x86_64-linux-gnu/libLLVM.so.* /lib/x86_64-linux-gnu/libLLVM-*.so))
LLVM_MONOLITHIC_DIR := $(dir $(LLVM_MONOLITHIC_SONAME))
LLVM_MONOLITHIC_NAME := $(notdir $(LLVM_MONOLITHIC_SONAME))
LLVM_INCLUDEDIR_FALLBACK := $(or $(shell for d in /usr/lib/llvm-*/include /usr/include third_party; do if [ -f "$$d/llvm-c/Core.h" ]; then echo "$$d"; break; fi; done),third_party)

ifneq ($(or $(findstring mingw,$(CC_MACHINE)),$(MSYSTEM)),)
EXEEXT := .exe
else
EXEEXT :=
endif

ifeq ($(EXEEXT),.exe)
PGY_WINDOWS_NATIVE_RUNTIME_PATH := /c/LLVM/bin:/c/Program Files/LLVM/bin:/c/ProgramData/mingw64/mingw64/bin:/c/msys64/ucrt64/bin:/c/msys64/clang64/bin:/c/msys64/mingw64/bin
ifneq ($(and $(MSYSTEM_PREFIX),$(filter 1,$(PGY_WINDOWS_BASH_IS_MSYS))),)
PGY_WINDOWS_NATIVE_RUNTIME_PATH := $(MSYSTEM_PREFIX)/bin:$(PGY_WINDOWS_NATIVE_RUNTIME_PATH)
endif
define pgy_run_native
PATH="$(PGY_WINDOWS_NATIVE_RUNTIME_PATH):$$PATH" $(1)
endef
else
define pgy_run_native
$(1)
endef
endif

# -----------------------------------------------------------------
# LLVM backend (enabled by default)
#   make                         - build with LLVM native backend (default)
#   make LLVM_ENABLED=0          - build without LLVM (C transpiler only)
# -----------------------------------------------------------------
LLVM_DIR     = third_party
LLVM_INSTALL = C:/Program Files/LLVM
LLVM_ENABLED ?= 1
STDLIB_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
STAGE4_DETERMINISM_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
FILESYSTEM_WALK_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
FUNCTION_PARAM_FLOW_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SELFHOST_PARSER_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SELFHOST_SEMANTIC_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SELFHOST_CODEGEN_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SELFHOST_DRIVER_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SELFHOST_ONE_MIR_DUAL_BACKEND_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-dual-backend-projection-test-smoke)
SELFHOST_SCALAR_GRAPH_PLAN_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-direct-mir-scalar-graph-plan-test-smoke)
SELFHOST_ONE_MIR_ARRAY_RETURN_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-array-return-projection-test-smoke)
SELFHOST_ONE_MIR_ARRAY_PARAM_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-array-param-projection-test-smoke)
SELFHOST_ONE_MIR_BOOL_LOGIC_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-bool-logic-projection-test-smoke)
SELFHOST_ONE_MIR_STRING_EQUALITY_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-string-equality-projection-test-smoke)
SELFHOST_ONE_MIR_STRING_EQUALITY_CONCAT_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-string-equality-concat-projection-test-smoke)
SELFHOST_ONE_MIR_STRING_BUILTIN_PROGRAM_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-string-builtin-program-projection-test-smoke)
SELFHOST_ONE_MIR_STRUCT_ARGUMENT_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-struct-argument-projection-test-smoke)
SELFHOST_ONE_MIR_TAGGED_ENUM_PAYLOAD_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-one-mir-tagged-enum-payload-projection-test-smoke)
SELFHOST_ROLE_OVERRIDE_REPLACEMENT_GATE ?= $(if $(filter 0,$(LLVM_ENABLED)),,self-host-role-override-replacement-test-smoke)
SELFHOST_HARD_DRIVER_FRONTIER ?= class_compare_return,class_as_strategy,class_compose_factory,device_slot_routine,defer_scope,class_node_field_access,function_clause_order_minimal
RUNTIME_PANIC_CODEGEN_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
SLOT_CONTRACT_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
AIR_NONIMPACT_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
AIR_NONIMPACT_CASE_LIMIT ?=
AIR_NONIMPACT_SHARD_COUNT ?=
AIR_NONIMPACT_SHARD_INDEX ?=
MEMORY_CONCURRENCY_BACKENDS ?= $(if $(filter 0,$(LLVM_ENABLED)),c,c llvm)
CC_TAG       := $(shell printf '%s' "$(CC_MACHINE)" | tr -c 'A-Za-z0-9_.-' '_')
CONFIG_STAMP = $(BUILD_DIR)/.config_llvm_$(LLVM_ENABLED)_$(CC_TAG).stamp

ifeq ($(origin BUILD_DIR), undefined)
  ifneq ($(filter /mnt/%,$(PROJECT_ROOT)),)
    ifeq ($(findstring mingw,$(CC_MACHINE)),)
      BUILD_DIR := $(TMPDIR)/pgy-$(notdir $(PROJECT_ROOT))-build
      BIN_DIR   := $(TMPDIR)/pgy-$(notdir $(PROJECT_ROOT))-bin
    endif
  endif
endif

ifneq ($(LLVM_ENABLED),0)
  ifneq ($(LLVM_CONFIG),)
    LLVM_INCLUDEDIR := $(shell $(LLVM_CONFIG) --includedir 2>/dev/null)
    LLVM_LIBDIR     := $(shell $(LLVM_CONFIG) --libdir 2>/dev/null)
    LLVM_LIBS       := $(shell $(LLVM_CONFIG) --libs --system-libs 2>/dev/null)
    CFLAGS  += -DPGY_LLVM_ENABLED -I$(LLVM_INCLUDEDIR)
    LDFLAGS_LLVM = -L$(LLVM_LIBDIR) $(LLVM_LIBS)
  else ifneq ($(LLVM_MONOLITHIC_SONAME),)
    CFLAGS  += -DPGY_LLVM_ENABLED -I$(LLVM_INCLUDEDIR_FALLBACK)
    LDFLAGS_LLVM = -L$(LLVM_MONOLITHIC_DIR) -l:$(LLVM_MONOLITHIC_NAME)
  else ifneq ($(findstring darwin,$(CC_MACHINE)),)
    # macOS: never fall through to the $(LLVM_INSTALL) Windows path.
    # If neither LLVM_CONFIG nor LLVM_MONOLITHIC_SONAME points at a
    # real macOS LLVM, disable the LLVM backend rather than poisoning
    # LDFLAGS with a path that does not exist on Darwin. ci-macos
    # already passes LLVM_ENABLED=0 to its sub-makes; sub-makes that
    # omit LLVM_ENABLED would otherwise inherit the Windows fallback
    # and the link command would fail looking for LLVM-C.
  else
    CFLAGS  += -DPGY_LLVM_ENABLED -I$(LLVM_DIR)
    LDFLAGS_LLVM = -L"$(LLVM_INSTALL)/lib" -lLLVM-C
  endif
endif

# -----------------------------------------------------------------
# Directories
# -----------------------------------------------------------------
SRC_DIR      = src
BUILD_DIR   ?= build
BIN_DIR     ?= bin
REPO_BIN_DIR := $(PROJECT_ROOT)/bin
LEXER_DIR    = $(SRC_DIR)/lexer
PARSER_DIR   = $(SRC_DIR)/parser
RUNTIME_DIR  = $(SRC_DIR)/runtime
ASYNC_DIR    = $(RUNTIME_DIR)/async
SEMANTIC_DIR = $(SRC_DIR)/semantic
CODEGEN_DIR  = $(SRC_DIR)/codegen
COMPILER_DIR = $(SRC_DIR)/compiler
COMMON_DIR   = $(SRC_DIR)/common

# -----------------------------------------------------------------
# Source groups
# -----------------------------------------------------------------
COMMON_SOURCES   = $(COMMON_DIR)/arena.c \
                   $(COMMON_DIR)/diagnostic_layer.c \
                   $(COMMON_DIR)/env_flags.c \
                   $(COMMON_DIR)/intent_observability_abi.c \
                   $(COMMON_DIR)/match_variant_policy.c \
                   $(COMMON_DIR)/numeric_parse.c \
                   $(COMMON_DIR)/pgy_builtin_type_table.c \
                   $(COMMON_DIR)/squiggle_class.c \
                   $(COMMON_DIR)/worker_boundary_storage_policy.c
LEXER_SOURCES    = $(LEXER_DIR)/lexer.c \
                   $(LEXER_DIR)/lexer_keywords.c \
                   $(LEXER_DIR)/lexer_token_debug.c
PARSER_SOURCES   = $(PARSER_DIR)/ast.c \
                   $(PARSER_DIR)/ast_analysis.c \
                   $(PARSER_DIR)/ast_identifier_ref_analysis.c \
                   $(PARSER_DIR)/ast_parallel_index_analysis.c \
                   $(PARSER_DIR)/ast_identity.c \
                   $(PARSER_DIR)/ast_identity_node.c \
                   $(PARSER_DIR)/ast_identity_api.c \
                   $(PARSER_DIR)/ast_try_let_lowering.c \
                   $(PARSER_DIR)/ast_thread_pool_analysis.c \
                   $(PARSER_DIR)/ast_async_constructors.c \
                   $(PARSER_DIR)/ast_destroy.c \
                   $(PARSER_DIR)/ast_destroy_domain.c \
                   $(PARSER_DIR)/ast_clone.c \
                   $(PARSER_DIR)/ast_constructors.c \
                   $(PARSER_DIR)/ast_decl_accessors.c \
                   $(PARSER_DIR)/ast_func_accessors.c \
                   $(PARSER_DIR)/ast_domain_accessors.c \
                   $(PARSER_DIR)/ast_block_match_event_accessors.c \
                   $(PARSER_DIR)/ast_role_type_accessors.c \
                   $(PARSER_DIR)/ast_expr_control_accessors.c \
                   $(PARSER_DIR)/ast_expr_call_accessors.c \
                   $(PARSER_DIR)/ast_async_lambda_accessors.c \
                   $(PARSER_DIR)/ast_parallel_accessors.c \
                   $(PARSER_DIR)/ast_domain_accessors_world.c \
                   $(PARSER_DIR)/ast_domain_constructors.c \
                   $(PARSER_DIR)/ast_world_constructors.c \
                   $(PARSER_DIR)/ast_intent_constructors.c \
                   $(PARSER_DIR)/ast_zone_constructors.c \
                   $(PARSER_DIR)/ast_domain_tail_constructors.c \
                   $(PARSER_DIR)/ast_intent_step_accessors.c \
                   $(PARSER_DIR)/ast_intent_step_mutators.c \
                   $(PARSER_DIR)/ast_zone_accessors.c \
                   $(PARSER_DIR)/ast_print.c \
                   $(PARSER_DIR)/ast_print_domain.c \
                   $(PARSER_DIR)/ast_print_event.c \
                   $(PARSER_DIR)/ast_print_expr.c \
                   $(PARSER_DIR)/ast_print_inline.c \
                   $(PARSER_DIR)/ast_print_inline_sink.c \
                   $(PARSER_DIR)/ast_print_intent.c \
                   $(PARSER_DIR)/ast_print_misc.c \
                   $(PARSER_DIR)/ast_print_world.c \
                   $(PARSER_DIR)/ast_print_zone.c \
                   $(PARSER_DIR)/parser.c \
                   $(PARSER_DIR)/parser_program.c \
                   $(PARSER_DIR)/parser_decl_hints.c \
                   $(PARSER_DIR)/parser_doc.c \
                   $(PARSER_DIR)/parser_enum.c \
                   $(PARSER_DIR)/parser_export.c \
                   $(PARSER_DIR)/parser_expr.c \
                   $(PARSER_DIR)/parser_expr_call_args.c \
                   $(PARSER_DIR)/parser_expr_lambda.c \
                   $(PARSER_DIR)/parser_expr_map_literal.c \
                   $(PARSER_DIR)/parser_expr_postfix.c \
                   $(PARSER_DIR)/parser_expr_string.c \
                   $(PARSER_DIR)/parser_expr_util.c \
                   $(PARSER_DIR)/parser_pin.c \
                   $(PARSER_DIR)/parser_parallel.c \
                   $(PARSER_DIR)/parser_stmt.c \
                   $(PARSER_DIR)/parser_statement_dispatch.c \
                   $(PARSER_DIR)/parser_name_tokens.c \
                   $(PARSER_DIR)/parser_type.c \
                   $(PARSER_DIR)/parser_zone_context.c \
                   $(PARSER_DIR)/parser_decl.c \
                   $(PARSER_DIR)/parser_decl_clause.c \
                   $(PARSER_DIR)/parser_decl_function_clause.c \
                   $(PARSER_DIR)/parser_decl_start.c \
                   $(PARSER_DIR)/parser_intent.c \
                   $(PARSER_DIR)/parser_intent_bindings.c \
                   $(PARSER_DIR)/parser_intent_defaults.c \
                   $(PARSER_DIR)/parser_intent_step.c \
                   $(PARSER_DIR)/parser_domain.c \
                   $(PARSER_DIR)/parser_domain_event.c \
                   $(PARSER_DIR)/parser_domain_projection.c \
                   $(PARSER_DIR)/parser_domain_relation_effect.c \
                   $(PARSER_DIR)/parser_domain_roster.c \
                   $(PARSER_DIR)/parser_domain_world.c \
                   $(PARSER_DIR)/parser_domain_zone.c \
                   $(PARSER_DIR)/parser_async.c
RUNTIME_SOURCES  = $(RUNTIME_DIR)/slot_manager.c \
                   $(RUNTIME_DIR)/slot_manager_core_ops.c \
                   $(RUNTIME_DIR)/slot_manager_storage.c \
                   $(RUNTIME_DIR)/slot_manager_pin.c \
                   $(RUNTIME_DIR)/slot_manager_query_lock.c \
                   $(RUNTIME_DIR)/slot_manager_secure_ops.c \
                   $(RUNTIME_DIR)/slot_type_utils.c \
                   $(RUNTIME_DIR)/slot_pool.c \
                   $(RUNTIME_DIR)/slot_pool_linked_list.c \
                   $(RUNTIME_DIR)/slot_pool_perf.c \
                   $(RUNTIME_DIR)/slot_security.c \
                   $(RUNTIME_DIR)/slot_security_fingerprint.c \
                   $(RUNTIME_DIR)/slot_security_crypto.c \
                   $(RUNTIME_DIR)/slot_security_memory.c \
                   $(RUNTIME_DIR)/slot_security_platform.c \
                   $(RUNTIME_DIR)/slot_security_sealed_payload.c \
                   $(RUNTIME_DIR)/slot_manager_security_stats.c \
                   $(RUNTIME_DIR)/slot_manager_scope.c \
                   $(RUNTIME_DIR)/party_runtime.c \
                   $(RUNTIME_DIR)/party_runtime_scheduler.c \
                   $(RUNTIME_DIR)/party_runtime_stats.c \
                   $(RUNTIME_DIR)/party_runtime_dispatch.c \
                   $(RUNTIME_DIR)/world_roster.c \
                   $(RUNTIME_DIR)/world_roster_async.c \
                   $(RUNTIME_DIR)/world_roster_lookup.c \
                   $(RUNTIME_DIR)/world_roster_plan_stats.c
ASYNC_SOURCES    = $(ASYNC_DIR)/concurrent_queue.c \
                   $(ASYNC_DIR)/async_scope.c \
                   $(ASYNC_DIR)/async_scope_patterns.c \
                   $(ASYNC_DIR)/fiber.c \
                   $(ASYNC_DIR)/scheduler_fiber_ops.c \
                   $(ASYNC_DIR)/scheduler.c
RUNTIME_SOURCES  += $(ASYNC_SOURCES)
RUNTIME_ASM_SOURCES = $(RUNTIME_DIR)/slot_asm.s
SEMANTIC_SOURCES = $(SEMANTIC_DIR)/type_system.c \
                   $(SEMANTIC_DIR)/type_system_identity.c \
                   $(SEMANTIC_DIR)/type_system_function.c \
                   $(SEMANTIC_DIR)/callable_contract_vocabulary.c \
                   $(SEMANTIC_DIR)/boundary_witness.c \
                   $(SEMANTIC_DIR)/type_system_slot.c \
                   $(SEMANTIC_DIR)/type_system_tuple.c \
                   $(SEMANTIC_DIR)/type_system_compat.c \
                   $(SEMANTIC_DIR)/type_effects.c \
                   $(SEMANTIC_DIR)/type_infer.c \
                   $(SEMANTIC_DIR)/type_env.c \
                   $(SEMANTIC_DIR)/symbol_table.c \
                   $(SEMANTIC_DIR)/type_checker.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_context_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_namespace_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_unsafe_block.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_assignment.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_assignment_path.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_diag.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_generic_diag.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_generic_support.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_generic_contracts.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_generic_effective_args.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_generic_validation.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_type_constraint.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_core.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_intern.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_validate.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_collect.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_labels.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_domain.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_world.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_zone.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_zone_inventory.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_zone_commands.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_zone_tail.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_intent.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_inventory.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_body.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_graph_decl_participants.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_dead_end.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_constructed.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_alias.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_diagnostics.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_storage.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata_index.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_metadata.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_domain.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_domain_label.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_lookup.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_stats.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_signature.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_alias.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_nominal.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_systemic.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage_domain_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_worklist.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_resolution_stage.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_type_alias.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_class_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_enum_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_overlay.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_index.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_index_callee.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_lookup.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_host_resource.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_program.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_program_predeclare.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_program_stats.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_func_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_func_types.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_func_param_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_func_action_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_relation_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_effect_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_decl_authority.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_lifecycle.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_maintenance.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_shape.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_projection_rules.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_zone_state.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ability_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_world_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_world_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_world_state.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_domain_slots.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_step_sequence.c \
                   $(SEMANTIC_DIR)/intent_using_fact_owner.c \
                   $(SEMANTIC_DIR)/intent_using_snapshot.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_step_outcome.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_compensation_coverage.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_typed_outcome.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_action_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_ability.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_on_inference.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_binding_context.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_bindings.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_types.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_contract_summary.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_authority.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_participants.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_transfer.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_role_fields.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_intent_control.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_role_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_party_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_roster_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_async_decl.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_async_channel.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_event.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_bind_stmt.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_qubit.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ability_ref.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_stdlib_use.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_module_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_loop_control.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_module_contract_diag.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ability_fields.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ability_match.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ability_where.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_classify.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_diag_context.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_diag.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_diag_helper_call.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_diag_constructor.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_assign.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_array_store.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_admission.c \
                   $(SEMANTIC_DIR)/collection_member_path_owner.c \
                   $(SEMANTIC_DIR)/collection_member_move_path_owner.c \
                   $(SEMANTIC_DIR)/collection_published_member_carrier_owner.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_result.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_mutation_effect.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_owned_string_candidate.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_owned_string_results.c \
                   $(SEMANTIC_DIR)/call_handoff_rule.c \
                   $(SEMANTIC_DIR)/collection_handoff_owner.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_member_transfer.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_private_push_current.c \
                   $(SEMANTIC_DIR)/collection_moved_member_restoration_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_borrow_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_borrow_argument.c \
                   $(SEMANTIC_DIR)/indexed_string_borrow_records.c \
                   $(SEMANTIC_DIR)/map_string_payload_view_owner.c \
                   $(SEMANTIC_DIR)/call_argument_move_order_owner.c                    $(SEMANTIC_DIR)/owned_string_transfer_owner.c \
                   $(SEMANTIC_DIR)/member_element_borrow_carrier_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_field_lineage.c \
                   $(SEMANTIC_DIR)/indexed_string_field_flow.c \
                   $(SEMANTIC_DIR)/indexed_string_result_inputs.c \
                   $(SEMANTIC_DIR)/indexed_string_option_payload.c \
                   $(SEMANTIC_DIR)/indexed_string_option_roles.c \
                   $(SEMANTIC_DIR)/indexed_string_permanent_element.c \
                   $(SEMANTIC_DIR)/indexed_string_permanent_roles.c \
                   $(SEMANTIC_DIR)/indexed_string_definition_recipe.c \
                   $(SEMANTIC_DIR)/indexed_string_definition_source.c \
                   $(SEMANTIC_DIR)/indexed_string_definition_flow.c \
                   $(SEMANTIC_DIR)/indexed_string_nonowner_risk.c \
                   $(SEMANTIC_DIR)/indexed_string_nonowner_checks.c \
                   $(SEMANTIC_DIR)/indexed_string_nonowner_receipts.c \
                   $(SEMANTIC_DIR)/indexed_string_nonowner_view.c \
                   $(SEMANTIC_DIR)/collection_ownership_fact_snapshot.c \
                   $(SEMANTIC_DIR)/collection_ownership_effect_capture.c \
                   $(SEMANTIC_DIR)/collection_ownership_source_snapshot.c \
                   $(SEMANTIC_DIR)/collection_ownership_source_evaluation.c \
                   $(SEMANTIC_DIR)/string_window_extent.c \
                   $(SEMANTIC_DIR)/string_window_extent_relations.c \
                   $(SEMANTIC_DIR)/string_window_extent_finalize.c \
                   $(SEMANTIC_DIR)/collection_owned_element_requirement_owner.c \
                   $(SEMANTIC_DIR)/collection_owned_element_requirement_record.c \
                   $(SEMANTIC_DIR)/collection_owned_element_requirement_argument.c \
                   $(SEMANTIC_DIR)/collection_owned_element_requirement_finalize.c \
                   $(SEMANTIC_DIR)/collection_owned_element_aggregate_capture_owner.c \
                   $(SEMANTIC_DIR)/collection_owned_element_graph_index_owner.c \
                   $(SEMANTIC_DIR)/collection_owned_element_member_requirement_owner.c \
                   $(SEMANTIC_DIR)/collection_owned_element_aggregate_proof.c \
                   $(SEMANTIC_DIR)/collection_owned_element_member_validation.c \
                   $(SEMANTIC_DIR)/array_storage_call_receipt_owner.c \
                   $(SEMANTIC_DIR)/array_storage_handoff_lifecycle_owner.c \
                   $(SEMANTIC_DIR)/array_storage_release_owner.c \
                   $(SEMANTIC_DIR)/array_storage_defer_release_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_borrow_receipts.c \
                   $(SEMANTIC_DIR)/indexed_string_loop_loan_owner.c \
                   $(SEMANTIC_DIR)/default_aggregate_move_owner.c \
                   $(SEMANTIC_DIR)/default_aggregate_move_walk.c \
                   $(SEMANTIC_DIR)/default_aggregate_call_move_owner.c \
                   $(SEMANTIC_DIR)/default_aggregate_call_move_apply.c \
                   $(SEMANTIC_DIR)/default_aggregate_move_rule.c \
                   $(SEMANTIC_DIR)/default_aggregate_copy_owner.c \
                   $(SEMANTIC_DIR)/default_aggregate_distinct_storage_owner.c \
                   $(SEMANTIC_DIR)/default_aggregate_put_back_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_read_path_owner.c \
                   $(SEMANTIC_DIR)/allocator_lane_loan_owner.c \
                   $(SEMANTIC_DIR)/formal_string_store_landing_owner.c \
                   $(SEMANTIC_DIR)/receiver_spelling.c \
                   $(SEMANTIC_DIR)/formal_string_store_landing_candidates.c \
                   $(SEMANTIC_DIR)/formal_string_store_landing_selection.c \
                   $(SEMANTIC_DIR)/formal_string_store_landing_finalize.c \
                   $(SEMANTIC_DIR)/formal_string_store_landing_select_owned.c \
                   $(SEMANTIC_DIR)/loan_copy_landing_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_named_call_owner.c \
                   $(SEMANTIC_DIR)/indexed_string_call_release_owner.c \
                   $(SEMANTIC_DIR)/array_storage_pending_call_receipt_owner.c \
                   $(SEMANTIC_DIR)/array_storage_deferred_replay_owner.c \
                   $(SEMANTIC_DIR)/array_storage_deferred_finalization_owner.c \
                   $(SEMANTIC_DIR)/array_storage_deferred_preservation_owner.c \
                   $(SEMANTIC_DIR)/array_storage_result_owner.c \
                   $(SEMANTIC_DIR)/array_storage_result_current.c \
                   $(SEMANTIC_DIR)/array_storage_deferred_string_read_owner.c \
                   $(SEMANTIC_DIR)/array_storage_element_receipt_owner.c \
                   $(SEMANTIC_DIR)/array_storage_element_path_owner.c \
                   $(SEMANTIC_DIR)/array_storage_element_lifetime_owner.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_boundaries.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_call.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_call_boundary.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_destructure.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_let.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_local_name_rule.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_bound_party_escape.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_let_slice.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtin_owner_let_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_let_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_let_view.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_let_slot_claim.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_param_summary.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_param_escapes.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_loan_admission.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_loan_owner_proof.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_ownership_return.c \
                    $(SEMANTIC_DIR)/type_checker/type_checker_channel_transport.c \
                    $(SEMANTIC_DIR)/type_checker/type_checker_visibility.c \
                    $(SEMANTIC_DIR)/type_checker/type_checker_builtins_projection.c \
                    $(SEMANTIC_DIR)/type_checker/type_checker_resolution_retired.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_type_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_host.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_host_method_generic.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_call.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_enum.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_lambda.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_member.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_member_access.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_lambda_capture.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_names.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_ops.c \
                   $(SEMANTIC_DIR)/operator_overload_rules.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_expr_collections.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_reflect.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_intent_observability.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_nominal.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_ownership_nominal.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_query.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_text_builder.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_query_channel.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_channel_state.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_state_tools.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_query_domain.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_query_world.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_resolve.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_secure_token.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_device_slot.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_slotops.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_slotops_view.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_cancel.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_collection_policy.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_collection_mutation_contract.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_scalar.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_map.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_collections.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_array.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_array_operations.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_channel_transport.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_variant.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_builtins_stdlib_body.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_domain_role_lookup.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_domain_projection.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_domain_projection_fields.c \
                   $(SEMANTIC_DIR)/domain_runtime_fact.c \
                   $(SEMANTIC_DIR)/domain_projection_path_fact.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_overlay_common.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_projection_path.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_world_embedding.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_decls_domain_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_domain_contracts.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_call_constructor.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_call_constructor_fields.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_call_contract_helpers.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_call_generic_where.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_call_generic_type_arguments.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_helpers_effects.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_helpers_resources.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_helpers_late.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_reference_argument.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_future_lifecycle.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_affine_storage_admission.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_slot_view_active.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_slot_view_boundary.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_effects.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_universe.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_resources.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_resource_merge.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_snapshot_lifecycle.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_loop_control.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_loop_snapshot.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_loop_summary.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_loops.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_branch.c \
                   $(SEMANTIC_DIR)/parallel_capture_facts.c \
                   $(SEMANTIC_DIR)/parallel_capture_storage_reach.c \
                   $(SEMANTIC_DIR)/parallel_capture_write_reach.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_parallel.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_parallel_join.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_statement_kinds.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_match_coverage.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow_match.c \
                   $(SEMANTIC_DIR)/type_checker/type_checker_flow.c \
                   $(SEMANTIC_DIR)/slot_analyzer.c \
                   $(SEMANTIC_DIR)/slot_analyzer_builtin.c \
                   $(SEMANTIC_DIR)/slot_analyzer_lookup.c \
                   $(SEMANTIC_DIR)/slot_analyzer_access.c \
                   $(SEMANTIC_DIR)/slot_analyzer_named_access.c \
                   $(SEMANTIC_DIR)/slot_analyzer_escape.c \
                   $(SEMANTIC_DIR)/slot_analyzer_summary.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_summary.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_evaluate_body.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_entry_index.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_closure_worklist.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_program_point_index_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_program_point_build.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_no_store_graph.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_consumer_navigation.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_result_paths.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_effects.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_copy_cut_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_declared_result_frame.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_dependencies.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_origin.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_consumers.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_destinations.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_array_storage_walk_identity_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_array_storage_program_point_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_array_storage_transfer_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_field_preservation_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_private_array_mutation.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_fact_snapshot.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_claim_publication.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_readfile_claims.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_loan_order.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_calls.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_values.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_string_lifetime.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_routines.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_body_calls.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_checked_calls.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_result_relation.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_deferred.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_publication_empty_collection.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_value_borrow_owner.c \
                   $(SEMANTIC_DIR)/typed_map_query_fact_owner.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_store_destroy.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_pending_relations.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_rows_capture.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_rows_capture_target.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_backing_rows_capture_entry.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_rows_check_memo.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_intent_call.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_input_claims.c \
                   $(SEMANTIC_DIR)/function_param_flow/function_param_flow_claims_snapshot.c \
                   $(SEMANTIC_DIR)/iteration_type_fact.c \
                   $(SEMANTIC_DIR)/destructure_type_fact.c \
                   $(SEMANTIC_DIR)/lifecycle_state.c \
                   $(SEMANTIC_DIR)/lifecycle_analyze.c \
                   $(SEMANTIC_DIR)/capability_analyze.c \
                   $(SEMANTIC_DIR)/callable_capability_inference.c \
                   $(SEMANTIC_DIR)/callable_capability_record.c \
                   $(SEMANTIC_DIR)/callable_capability_dispatch.c \
                   $(SEMANTIC_DIR)/region_escape_fact.c \
                   $(SEMANTIC_DIR)/region_retention_summary.c \
                   $(SEMANTIC_DIR)/region_retention_summary_user.c \
                   $(SEMANTIC_DIR)/semantic_landing_fixed_point_owner.c \
                   $(SEMANTIC_DIR)/semantic.c \
                   $(SEMANTIC_DIR)/nominal_layer_capacity_owner.c \
                   $(SEMANTIC_DIR)/callable_occurrence_receipt.c \
                   $(SEMANTIC_DIR)/semantic_result.c \
                   $(SEMANTIC_DIR)/semantic_diagnostic_json.c
CODEGEN_SOURCES  = $(CODEGEN_DIR)/c/transpiler_allocator_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_text_builder_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_async_parallel_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_parallel_join_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_parallel_join_reduce_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_call_constructor_result_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_call_subject_arg_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_call_result_option_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_class_constructor_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_constructor_channel_guard.c \
                   $(CODEGEN_DIR)/c/transpiler_constructor_arg_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_context.c \
                   $(CODEGEN_DIR)/codegen_channel_runtime_abi.c \
                   $(CODEGEN_DIR)/codegen_hashmap_key_policy.c \
                   $(CODEGEN_DIR)/codegen_match_subject_lookup.c \
                   $(CODEGEN_DIR)/codegen_match_variant_policy.c \
                   $(CODEGEN_DIR)/codegen_type_decl_dependency.c \
                   $(CODEGEN_DIR)/codegen_scalar_arithmetic_policy.c \
                   $(CODEGEN_DIR)/codegen_subject_argument_policy.c \
                   $(CODEGEN_DIR)/codegen_slot_type_policy.c \
                   $(CODEGEN_DIR)/domain_frontier_policy.c \
                   $(CODEGEN_DIR)/domain_frontier_graph.c \
                   $(CODEGEN_DIR)/host_decl_compat.c \
                   $(CODEGEN_DIR)/intent_binding_metadata_view.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_observability_builtin_emit.c \
                   $(CODEGEN_DIR)/thread_pool_usage.c \
                   $(CODEGEN_DIR)/c/transpiler_channel_type_query.c \
                   $(CODEGEN_DIR)/c/transpiler_class_decl_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_type_decl_schedule.c \
                   $(CODEGEN_DIR)/c/transpiler_collection_runtime_suffix.c \
                   $(CODEGEN_DIR)/c/transpiler_block_intent_helpers.c \
                   $(CODEGEN_DIR)/c/transpiler_block_intent_rebind_helpers.c \
                   $(CODEGEN_DIR)/c/transpiler_block_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_defer_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_entry.c \
                   $(CODEGEN_DIR)/c/transpiler_symbols.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_lookup.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_field_view.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_slot_view.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_zone_refresh_view.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_role_roster_slot_view.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_method_view.c \
                   $(CODEGEN_DIR)/c/transpiler_decl_host_lookup.c \
                   $(CODEGEN_DIR)/c/transpiler_destructure_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_constructor_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_ability_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_nominal_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_provenance_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_role_include_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_enum_constructor_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_role_ability_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_role_ability_mir_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_role_methods_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_role_ability_names.c \
                   $(CODEGEN_DIR)/c/transpiler_roster_decl_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_enum.c \
                   $(CODEGEN_DIR)/c/transpiler_enum_decl_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_enum_method_names.c \
                   $(CODEGEN_DIR)/c/transpiler_event_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_event_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_extern.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_clone_value_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_release_value_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_builtin_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_type_infer_call_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_builtin_dispatch.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_core_builtins_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_member_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_member_slot.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_spawn_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_core_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_type_infer.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_composite_literal_emit.c \
                   $(CODEGEN_DIR)/codegen_place_order.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_assignment_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_dispatch_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_dispatch_operand.c \
                   $(CODEGEN_DIR)/c/transpiler_host_field_identifier.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_user_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_call_argument_order.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_domain_query_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_io_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_array_access_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_literal_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_party_instance_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_projection_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_channel_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_collection_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_collection_support.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_map_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_queue_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_type_infer.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_misc_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_scalar_builtin.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_scalar_string.c \
                   $(CODEGEN_DIR)/c/transpiler_slot_runtime_row.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_stdlib_scalar_unary.c \
                   $(CODEGEN_DIR)/c/transpiler_expr_unary_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_format.c \
                   $(CODEGEN_DIR)/c/transpiler_func_class_flow_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_func_flow_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_future_type_query.c \
                   $(CODEGEN_DIR)/c/transpiler_control_flow_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_statement_dispatch.c \
                   $(CODEGEN_DIR)/c/transpiler_match_bindings.c \
                   $(CODEGEN_DIR)/c/transpiler_match_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_specialization_registry.c \
                   $(CODEGEN_DIR)/c/transpiler_specialization_scan.c \
                   $(CODEGEN_DIR)/c/transpiler_specialization_type_name_scan.c \
                   $(CODEGEN_DIR)/c/transpiler_tuple_specialization_registry.c \
                   $(CODEGEN_DIR)/c/transpiler_type_result_mapping_helpers.c \
                   $(CODEGEN_DIR)/c/transpiler_func_forward_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_func_forward_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_func_forward_metadata.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_binding_query.c \
                   $(CODEGEN_DIR)/c/transpiler_hosted_method_body_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_class_naming.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_class_specialization_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_param_query.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_specialization_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_generic_method_specialization_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_cleanup_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_typed_execution.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_failure_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_emit_metadata_helpers.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_prologue_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_step_completion_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_context.c \
                   $(CODEGEN_DIR)/c/transpiler_host_self_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_participant.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_zone_binding_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_intent_zone_slot.c \
                   $(CODEGEN_DIR)/c/transpiler_inventory_view.c \
                   $(CODEGEN_DIR)/c/transpiler_let_box_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_let_channel_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_let_collection_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_let_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_let_slot_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_let_type_register_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_lambda_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_log_normalize.c \
                   $(CODEGEN_DIR)/c/transpiler_log_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mangled_name.c \
                   $(CODEGEN_DIR)/c/transpiler_misc_decl.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_expr_ssa.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_assignment_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_block_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_block_emit_helpers.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_block_schedule_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_resource_hook_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_resource_op_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_self_field_slots.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_stmt_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_contract.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_effective_type.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_emission_mapping_contract.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_emission_contract.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_emit_state.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_func_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_string_result.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_func_param_bindings.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_func_ssa_locals_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_local_binding.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_local_type_lookup.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_local_facts.c \
                   $(CODEGEN_DIR)/c/transpiler_parallel_capture.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_inventory_intent_alias_collect.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_inventory_intent_collect.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_intent_query.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_cfg_policy.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_cfg_control_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_destructure_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_match_pattern_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_match_payload_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_match_region_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_match_condition_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_pin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_pending_uses.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_phi_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_phi_type_owner.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_preserved_let_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_resource_op_core.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_resource_name.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_reason.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_reason_classifier.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_signature.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_entry.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_lookup.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_map.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_terminator_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_names.c \
                   $(CODEGEN_DIR)/c/transpiler_mir_ssa_utils.c \
                   $(CODEGEN_DIR)/c/transpiler_nominal.c \
                   $(CODEGEN_DIR)/c/transpiler_option_context.c \
                   $(CODEGEN_DIR)/c/transpiler_operator.c \
                   $(CODEGEN_DIR)/c/transpiler_overlay_host_fields.c \
                   $(CODEGEN_DIR)/c/transpiler_overlay_projection.c \
                   $(CODEGEN_DIR)/c/transpiler_overlay_zone_bind.c \
                   $(CODEGEN_DIR)/c/transpiler_overlay_zone_relation_bind.c \
                   $(CODEGEN_DIR)/c/transpiler_domain_receiver_query.c \
                   $(CODEGEN_DIR)/c/transpiler_projection_sync.c \
                   $(CODEGEN_DIR)/c/transpiler_relation_effect_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_projection.c \
                   $(CODEGEN_DIR)/c/transpiler_projection_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_role_ability.c \
                   $(CODEGEN_DIR)/c/transpiler_slot_builtin_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_spawn_channel_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_slot_target.c \
                   $(CODEGEN_DIR)/c/transpiler_thread_pool.c \
                   $(CODEGEN_DIR)/c/transpiler_select.c \
                   $(CODEGEN_DIR)/c/transpiler_type_alias.c \
                   $(CODEGEN_DIR)/c/transpiler_type_declarator.c \
                   $(CODEGEN_DIR)/c/transpiler_type_mapping.c \
                   $(CODEGEN_DIR)/c/transpiler_type_name_utils.c \
                   $(CODEGEN_DIR)/c/transpiler_type_render.c \
                   $(CODEGEN_DIR)/c/transpiler_type_require.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_action_cause_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_decl_dispatch.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_decl_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_frontier_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_methods_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_specialization_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_zone_struct_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_world_decl_dispatch.c \
                   $(CODEGEN_DIR)/c/transpiler_world_derived_state_emit.c \
                   $(CODEGEN_DIR)/c/transpiler_world_frontier_inputs.c \
                   $(CODEGEN_DIR)/c/transpiler_world_select_event_emit.c \
                   $(CODEGEN_DIR)/transpiler.c
COMPILER_SOURCES = $(COMPILER_DIR)/compiler.c \
                   $(COMPILER_DIR)/compiler_self_host_artifact.c \
                   $(COMPILER_DIR)/compiler_result.c \
                   $(COMPILER_DIR)/compiler_process.c \
                   $(COMPILER_DIR)/compiler_transient_artifact_workspace.c \
                   $(COMPILER_DIR)/driver_self_host_selection_owner.c \
                   $(COMPILER_DIR)/driver_self_host_llvm_selection_owner.c \
                   $(COMPILER_DIR)/driver_binary_output_owner.c \
                   $(COMPILER_DIR)/self_host/self_host_driver.c \
                   $(COMPILER_DIR)/self_host/self_host_source_stdout_owner.c \
                   $(COMPILER_DIR)/self_host/self_host_debug_driver.c \
                   $(COMPILER_DIR)/self_host/self_host_machine_manifest_artifact_owner.c \
                   $(COMPILER_DIR)/self_host/self_host_mir_artifact_owner.c \
                    $(COMPILER_DIR)/self_host/self_host_mir_diagnostic_stdout_owner.c \
                    $(COMPILER_DIR)/self_host/self_host_public_diagnostic_wire_owner.c \
                    $(COMPILER_DIR)/self_host/self_host_public_diagnostic_stdout_process_owner.c \
                    $(COMPILER_DIR)/self_host/self_host_artifact_process_owner.c \
                    $(COMPILER_DIR)/self_host/self_host_child_io_authority.c \
                   $(COMPILER_DIR)/self_host/self_host_llvm_driver.c \
                   $(COMPILER_DIR)/self_host/self_host_llvm_ir_artifact_owner.c \
                   $(COMPILER_DIR)/self_host/self_host_llvm_ir_stdout_owner.c \
                   $(COMPILER_DIR)/compiler_llvm.c \
                   $(COMPILER_DIR)/dir.c \
                   $(COMPILER_DIR)/dir/dir_storage.c \
                   $(COMPILER_DIR)/dir/dir_collect.c \
                   $(COMPILER_DIR)/dir/dir_collect_intent.c \
                   $(COMPILER_DIR)/dir/dir_collect_domain.c \
                   $(COMPILER_DIR)/dir/dir_validate.c \
                   $(COMPILER_DIR)/dir/dir_validate_domain_topology.c \
                   $(COMPILER_DIR)/dir/dir_validate_domain_runtime.c \
                   $(COMPILER_DIR)/dir/dir_validate_intent.c \
                   $(COMPILER_DIR)/io_boundary_builtin.c \
                   $(COMPILER_DIR)/air/air_names.c \
                   $(COMPILER_DIR)/air/air_drift.c \
                   $(COMPILER_DIR)/air.c \
                   $(COMPILER_DIR)/air_program_access.c \
                   $(COMPILER_DIR)/air/air_boundary.c \
                   $(COMPILER_DIR)/air/air_boundary_walk.c \
                   $(COMPILER_DIR)/air/air_dump.c \
                   $(COMPILER_DIR)/air/air_dump_json.c \
                   $(COMPILER_DIR)/air/air_vocabulary.c \
                   $(COMPILER_DIR)/air/air_erasure_squiggle.c \
                   $(COMPILER_DIR)/execution_lane.c \
                   $(COMPILER_DIR)/air/air_execution_lane.c \
                   $(COMPILER_DIR)/air/air_boundary_evidence_policy.c \
                   $(COMPILER_DIR)/air/air_evidence_node.c \
                   $(COMPILER_DIR)/air/air_evidence_ast.c \
                   $(COMPILER_DIR)/air/air_evidence_hir.c \
                   $(COMPILER_DIR)/air/air_evidence_mir.c \
                   $(COMPILER_DIR)/air/air_intent_certificate.c \
                   $(COMPILER_DIR)/air/air_evidence_mir_facts.c \
                   $(COMPILER_DIR)/air/air_evidence_mir_pin.c \
                   $(COMPILER_DIR)/air/air_evidence_runtime.c \
                   $(COMPILER_DIR)/air/air_evidence_dag.c \
                   $(COMPILER_DIR)/air/air_evidence_rir.c \
                   $(COMPILER_DIR)/air/air_evidence_rir_match.c \
                   $(COMPILER_DIR)/air/air_evidence_rir_propagation.c \
                   $(COMPILER_DIR)/air/air_evidence_rir_boundary.c \
                   $(COMPILER_DIR)/air/air_validate_global_evidence.c \
                   $(COMPILER_DIR)/air/air_validate_boundary_summary.c \
                   $(COMPILER_DIR)/air/air_validate_summary_counters.c \
                   $(COMPILER_DIR)/air/air_validate_boundary_evidence.c \
                   $(COMPILER_DIR)/air/air_validate_evidence.c \
                   $(COMPILER_DIR)/air/air_validate.c \
                   $(COMPILER_DIR)/air/air_validate_machine_layer.c \
                   $(COMPILER_DIR)/air/air_verify_global.c \
                   $(COMPILER_DIR)/air/air_verify.c \
                   $(COMPILER_DIR)/air/air_verify_provenance.c \
                   $(COMPILER_DIR)/air/air_evidence_certificate.c \
                   $(COMPILER_DIR)/rir.c \
                   $(COMPILER_DIR)/rir/rir_names.c \
                    $(COMPILER_DIR)/rir/rir_public_surface.c \
                    $(COMPILER_DIR)/rir/rir_dump_json.c \
                    $(COMPILER_DIR)/rir/rir_validation.c \
                    $(COMPILER_DIR)/rir/rir_validation_dir.c \
                    $(COMPILER_DIR)/rir/rir_flow_state.c \
                    $(COMPILER_DIR)/rir/rir_flow.c \
                    $(COMPILER_DIR)/rir/rir_flow_enrichment.c \
                    $(COMPILER_DIR)/rir/rir_resource_flow_symbols.c \
                    $(COMPILER_DIR)/rir/rir_facts.c \
                   $(COMPILER_DIR)/rir/rir_scope_storage.c \
                   $(COMPILER_DIR)/rir/rir_builder.c \
                   $(COMPILER_DIR)/rir/rir_builder_walk.c \
                   $(COMPILER_DIR)/rir/rir_builder_intent.c \
                   $(COMPILER_DIR)/hir/hir_analysis.c \
                   $(COMPILER_DIR)/hir/hir_cfg.c \
                   $(COMPILER_DIR)/hir/hir_cfg_phi.c \
                   $(COMPILER_DIR)/hir/hir_lower_cfg_blocks.c \
                   $(COMPILER_DIR)/hir/hir_lower_cfg.c \
                   $(COMPILER_DIR)/hir/hir_lower_intent_cfg.c \
                   $(COMPILER_DIR)/hir/hir_routine_cfg.c \
                   $(COMPILER_DIR)/hir/hir_callgraph.c \
                   $(COMPILER_DIR)/hir/hir_nominal_layer_capacity.c \
                   $(COMPILER_DIR)/hir/hir_intent_using.c \
                   $(COMPILER_DIR)/hir/hir_semantic_fact_projection.c \
                   $(COMPILER_DIR)/hir/hir_domain_runtime_fact_projection.c \
                   $(COMPILER_DIR)/hir/hir_region_escape_facts.c \
                   $(COMPILER_DIR)/hir/hir_region_escape_validate.c \
                   $(COMPILER_DIR)/mir.c \
                   $(COMPILER_DIR)/mir/mir_lower_declaration_inventory.c \
                   $(COMPILER_DIR)/mir/mir_lower_request.c \
                   $(COMPILER_DIR)/mir/mir_region_escape_facts.c \
                   $(COMPILER_DIR)/mir/mir_hir_block_projection.c \
                   $(COMPILER_DIR)/mir/mir_hir_fact_transfer.c \
                   $(COMPILER_DIR)/mir/mir_hir_flow_fact_copy.c \
                   $(COMPILER_DIR)/mir/mir_iteration_type_facts.c \
                   $(COMPILER_DIR)/mir/mir_destructure_type_facts.c \
                   $(COMPILER_DIR)/mir/mir_timing.c \
                   $(COMPILER_DIR)/mir/mir_parallel_capture_facts.c \
                   $(COMPILER_DIR)/mir/mir_generic_method_specialization.c \
                   $(COMPILER_DIR)/mir/mir_generic_method_specialization_validate.c \
                   $(COMPILER_DIR)/mir/mir_branch_source_facts.c \
                   $(COMPILER_DIR)/mir/mir_branch_case_facts.c \
                   $(COMPILER_DIR)/mir/mir_branch_collection_transitions.c \
                   $(COMPILER_DIR)/mir/mir_collection_owned_birth.c \
                   $(COMPILER_DIR)/mir/mir_collection_deferred_retirements.c \
                   $(COMPILER_DIR)/mir/mir_collection_transition_validation.c \
                   $(COMPILER_DIR)/mir/mir_loop_bindings.c \
                   $(COMPILER_DIR)/mir/mir_loop_collection_cleanup.c \
                   $(COMPILER_DIR)/mir/mir_loop_collection_cleanup_synthesis.c \
                   $(COMPILER_DIR)/mir/mir_inout_member_copyout_owner.c \
                   $(COMPILER_DIR)/collection_owned_local_transition_owner.c \
                   $(COMPILER_DIR)/hir/hir_collection_owned_local_transition_adapter.c \
                   $(COMPILER_DIR)/hir/hir_collection_source_execution.c \
                   $(COMPILER_DIR)/mir/mir_signature_metadata.c \
                   $(COMPILER_DIR)/mir/mir_source_provenance.c \
                   $(COMPILER_DIR)/mir/mir_source_shape.c \
                   $(COMPILER_DIR)/mir/mir_source_lifecycle_shape.c \
                   $(COMPILER_DIR)/mir/mir_source_node_name.c \
                   $(COMPILER_DIR)/mir/mir_source_local_types.c \
                   $(COMPILER_DIR)/mir/mir_source_local_types_capture.c \
                   $(COMPILER_DIR)/mir/mir_source_local_type_shape.c \
                   $(COMPILER_DIR)/mir/mir_source_local_expr_binding_facts.c \
                   $(COMPILER_DIR)/mir/mir_source_local_expr_call_facts.c \
                   $(COMPILER_DIR)/mir/mir_source_local_expr_types.c \
                   $(COMPILER_DIR)/mir/mir_speculation_facts.c \
                   $(COMPILER_DIR)/mir/mir_source_inventory_build.c \
                   $(COMPILER_DIR)/mir/mir_names.c \
                   $(COMPILER_DIR)/mir/mir_lifecycle.c \
                   $(COMPILER_DIR)/mir/mir_json_dump.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_collection_facts.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_value_release.c \
                   $(COMPILER_DIR)/mir/map-storage-birth-proof.c \
                   $(COMPILER_DIR)/mir/mir_json_local_ref.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_intent_execution.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_decl.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_domain_topology.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_domain_runtime.c \
                   $(COMPILER_DIR)/mir/mir_json_expression_graph_materialize.c \
                   $(COMPILER_DIR)/mir/mir_json_expression_graph.c \
                   $(COMPILER_DIR)/mir/mir_json_generic_method_specialization.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_flow.c \
                   $(COMPILER_DIR)/mir/mir_json_dump_runtime_abi.c \
                   $(COMPILER_DIR)/mir/mir_base_helpers.c \
                   $(COMPILER_DIR)/mir/mir_program_inventory.c \
                   $(COMPILER_DIR)/mir/mir_public_surface.c \
                   $(COMPILER_DIR)/mir/mir_lower_population.c \
                   $(COMPILER_DIR)/mir/mir_resource_runtime_population.c \
                   $(COMPILER_DIR)/mir/mir_program_fact_validate.c \
                   $(COMPILER_DIR)/mir/mir_program_validate.c \
                   $(COMPILER_DIR)/mir/mir_call_fact.c \
                   $(COMPILER_DIR)/mir/mir_validation.c \
                   $(COMPILER_DIR)/mir/mir_cleanup_fact_names.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_pin.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_cleanup_fact.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_roots.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_cleanup_roots.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_cleanup_root_membership.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_edges.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_validate.c \
                   $(COMPILER_DIR)/mir/mir_cfg_contract_validate_cleanup.c \
                   $(COMPILER_DIR)/mir/mir_abi_layout.c \
                   $(COMPILER_DIR)/mir/mir_nominal_abi_layout.c \
                   $(COMPILER_DIR)/machine_layer_manifest.c \
                   $(COMPILER_DIR)/mir/mir_machine_layer.c \
                   $(COMPILER_DIR)/mir/mir_abi_resource_runtime.c \
                   $(COMPILER_DIR)/mir/mir_abi_resource_runtime_constructed.c \
                   $(COMPILER_DIR)/mir/mir_abi_resource_runtime_mir.c \
                   $(COMPILER_DIR)/mir/mir_text_builder_abi.c \
                   $(COMPILER_DIR)/mir/mir_surface_usage.c \
                   $(COMPILER_DIR)/mir/mir_domain_topology.c \
                   $(COMPILER_DIR)/mir/mir_domain_runtime.c \
                   $(COMPILER_DIR)/verified_projection_plan.c \
                   $(COMPILER_DIR)/verified_parallel_capture_plan.c \
                   $(COMPILER_DIR)/verified_region_plan.c \
                   $(COMPILER_DIR)/mir/mir_fact_validate.c \
                   $(COMPILER_DIR)/mir/mir_fact_surface_validate.c \
                   $(COMPILER_DIR)/mir/mir_fact_surface_validate_resource.c \
                   $(COMPILER_DIR)/mir/mir_fact_terminator_validate.c \
                   $(COMPILER_DIR)/mir/mir_ability_ref.c \
                   $(COMPILER_DIR)/mir/mir_decl_field_claim_abi.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_authority.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_generic_metadata.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_refresh.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_zone_state.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_world_directive.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_world_directive_access.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_world_directive_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_world_state.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_zone_state_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_world_state_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_shape.c \
                   $(COMPILER_DIR)/decl_field_model.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_fields.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_variants.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_role_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_shape_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_method_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_validate.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_access.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_zone_access.c \
                   $(COMPILER_DIR)/mir/mir_decl_header_methods.c \
                   $(COMPILER_DIR)/mir/mir_decl_headers.c \
                   $(COMPILER_DIR)/mir/mir_stmt_population.c \
                   $(COMPILER_DIR)/mir/mir_stmt_population_resource_ops.c \
                   $(COMPILER_DIR)/mir/mir_stmt_population_source.c \
                   $(COMPILER_DIR)/mir/mir_stmt_source_inventory.c \
                   $(COMPILER_DIR)/mir/mir_stmt_source.c \
                   $(COMPILER_DIR)/mir/mir_non_cfg_stmt_population.c \
                   $(COMPILER_DIR)/mir/mir_ssa_rename.c \
                   $(COMPILER_DIR)/mir/mir_ssa_use_edges.c \
                   $(COMPILER_DIR)/mir/mir_liveness_dce.c \
                   $(COMPILER_DIR)/mir/mir_liveness_summary.c \
                   $(COMPILER_DIR)/mir/mir_dce.c \
                   $(COMPILER_DIR)/mir/mir_cleanup.c \
                   $(COMPILER_DIR)/mir/mir_string_result.c \
                   $(COMPILER_DIR)/mir/mir_string_result_local.c \
                   $(COMPILER_DIR)/mir/mir_string_leaves.c \
                   $(COMPILER_DIR)/mir/mir_value_release.c \
                   $(COMPILER_DIR)/mir/mir_value_release_flow.c \
                   $(COMPILER_DIR)/mir/mir_value_release_names.c \
                   $(COMPILER_DIR)/mir/mir_value_release_read.c \
                   $(COMPILER_DIR)/mir/mir_value_release_expr.c \
                   $(COMPILER_DIR)/mir/mir_value_release_object.c \
                   $(COMPILER_DIR)/mir/mir_object_storage.c \
                   $(COMPILER_DIR)/mir/mir_value_release_calls.c \
                   $(COMPILER_DIR)/mir/mir_value_release_makers.c \
                   $(COMPILER_DIR)/mir/mir_value_release_give.c \
                   $(COMPILER_DIR)/mir/mir_value_release_take.c \
                   $(COMPILER_DIR)/mir/mir_value_release_mention.c \
                   $(COMPILER_DIR)/mir/mir_value_release_fields.c \
                   $(COMPILER_DIR)/mir/mir_value_release_look.c \
                   $(COMPILER_DIR)/mir/mir_storage_type.c \
                   $(COMPILER_DIR)/mir/mir_value_release_uses.c \
                   $(COMPILER_DIR)/mir/mir_intent_step_emit.c \
                   $(COMPILER_DIR)/mir/mir_intent.c \
                   $(COMPILER_DIR)/mir/mir_intent_execution_graph.c \
                   $(COMPILER_DIR)/mir/mir_intent_execution.c \
                   $(COMPILER_DIR)/mir/mir_intent_execution_validate.c \
                   $(COMPILER_DIR)/mir/mir_intent_fact.c \
                   $(COMPILER_DIR)/mir/mir_type_helpers.c \
                   $(COMPILER_DIR)/hir.c \
                   $(COMPILER_DIR)/hir/hir_iteration_flow_facts.c \
                   $(COMPILER_DIR)/hir/hir_destructure_type_facts.c \
                   $(COMPILER_DIR)/hir/hir_routines.c \
                   $(COMPILER_DIR)/hir/hir_destroy.c \
                   $(COMPILER_DIR)/hir/hir_public.c \
                   $(COMPILER_DIR)/hir/hir_validate.c \
                   $(COMPILER_DIR)/module_loader.c \
                   $(COMPILER_DIR)/module_normalizer.c \
                   $(COMPILER_DIR)/module_normalizer_refs.c \
                   $(COMPILER_DIR)/module_normalizer_domain_refs.c \
                   $(COMPILER_DIR)/module_normalizer_scope.c \
                   $(COMPILER_DIR)/module_normalizer_shadow.c \
                   $(COMPILER_DIR)/import_stack.c \
                   $(COMPILER_DIR)/import_resolver.c \
                   $(COMPILER_DIR)/import_resolver_program_load.c \
                   $(COMPILER_DIR)/import_resolver_paths.c \
                   $(COMPILER_DIR)/driver_app.c \
                   $(COMPILER_DIR)/driver_usage.c \
                   $(COMPILER_DIR)/driver_diag.c \
                   $(COMPILER_DIR)/driver_scaffold.c \
                   $(COMPILER_DIR)/driver_scaffold_project.c \
                   $(COMPILER_DIR)/compiler_toolchain.c \
                   $(COMPILER_DIR)/compiler_release_artifact_policy.c \
                   $(COMPILER_DIR)/target_capability_contract.c \
                   $(COMPILER_DIR)/compiler_runtime_cache.c \
                   $(COMPILER_DIR)/runtime_none_contract.c \
                   $(COMPILER_DIR)/forin_desugar.c \
                   $(COMPILER_DIR)/match_subject_single_evaluation_desugar.c \
                   $(COMPILER_DIR)/path_utils.c \
                   $(COMPILER_DIR)/llvm_runner.c \
                   $(COMPILER_DIR)/c_runner.c \
                   $(COMPILER_DIR)/repl.c \
                   $(COMPILER_DIR)/self_host/self_host_fmt_driver.c \
                   $(COMPILER_DIR)/fmt.c \
                   $(COMPILER_DIR)/pkg.c \
                   $(COMPILER_DIR)/pkg_lock.c \
                   $(COMPILER_DIR)/pkg_manifest.c \
                   $(COMPILER_DIR)/debugger.c \
                   $(COMPILER_DIR)/propagation_graph.c \
                   $(COMPILER_DIR)/propagation_graph_build.c

# LLVM backend sources (only compiled when LLVM_ENABLED=1)
ifneq ($(LLVM_ENABLED),0)
  LLVM_BACKEND_SOURCES = $(CODEGEN_DIR)/llvm/llvm_backend.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_ast_type.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_forward_declare.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_type_render.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_type_map.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_type_map_tuple.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_type_map_generics.c \
                        $(CODEGEN_DIR)/llvm/llvm_backend_type_registry.c \
                        $(CODEGEN_DIR)/llvm/llvm_boundary_slot_param.c \
                        $(CODEGEN_DIR)/llvm/llvm_debug_flags.c \
                        $(CODEGEN_DIR)/llvm/llvm_type.c \
                   $(CODEGEN_DIR)/llvm/llvm_api.c \
                   $(CODEGEN_DIR)/llvm/llvm_api_codegen_entry.c \
                   $(CODEGEN_DIR)/llvm/llvm_target_machine.c \
                   $(CODEGEN_DIR)/llvm/llvm_backend_generic.c \
                   $(CODEGEN_DIR)/llvm/llvm_pipeline.c \
                   $(CODEGEN_DIR)/llvm/llvm_main_wrapper.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_routine_emit.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_typed_execution.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_emit_support.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_setup.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_cleanup.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_step_context.c \
                         $(CODEGEN_DIR)/llvm/llvm_intent_trace.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry_aux.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry_arrays.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry_collections.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry_resources.c \
                         $(CODEGEN_DIR)/llvm/llvm_registry_resource_types.c \
                         $(CODEGEN_DIR)/llvm/llvm_error.c \
                          $(CODEGEN_DIR)/llvm/llvm_register.c \
                          $(CODEGEN_DIR)/llvm/llvm_register_nominal_order.c \
                          $(CODEGEN_DIR)/llvm/llvm_registration_names.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_row.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_attrs.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_bitcode_freshness.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_aggregate_return.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_core_builtin_decl.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_require.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_raw_collections.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_channels.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_secure_slot_decl.c \
                          $(CODEGEN_DIR)/llvm/llvm_runtime_task_memory_decl.c \
                        $(CODEGEN_DIR)/llvm/llvm_event.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_contract.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_signature.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_string_result.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_region_scope.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_await_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_bind_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_block_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_block_exprs_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_block_scope.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_lifecycle_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_host_field.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_pin_region.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_resource_claim.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_resource_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_source_def_copy.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_source_resource_defs.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_store_coercion.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_async_fact.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_allocas.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_array_registry.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_expected_type.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_element_type.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_local_type_lookup.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_scope_bind.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_slice_fact.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_param_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_type_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_vars.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_phi.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_cfg_control.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_match_pattern.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_match_region.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_match_condition.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_for_in_control.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_loop_control.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_mir_meta.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_zone.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_zone_bind.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_effect.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_flow.c \
                        $(CODEGEN_DIR)/llvm/llvm_intent_forward.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_internal.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_decl_lookup.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_field_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_slot_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_zone_refresh_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_zone_state_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_role_roster_slot_view.c \
                        $(CODEGEN_DIR)/llvm/llvm_inventory_host_methods.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_aggregate.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_cast.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_array_access.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_emit_support.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_aggregate_utils.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_assignment_member_projection.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_assignment_projection.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_await_task.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_banner_string_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_boundary_projection_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_common.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_array_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_clone_value.c \
                        $(CODEGEN_DIR)/llvm/llvm_release_value.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_array_hof.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_array_raw_nominal_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_allocator_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_text_builder_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_box_array_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_args.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_collections_map_exports.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_collections_extended.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_list_extended.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_collections_require.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_dispatch.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_builtin_families.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_intent_policy.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_errors.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_hosted.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_variable.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_queue_extended.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_methods_domain_slice.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_methods_vtable_dispatch.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_methods_world_effect_sync.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_projection_sync.c \
                        $(CODEGEN_DIR)/llvm/llvm_channel_target.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_channel.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_collection_base_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_constructor_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_enum_constructor.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_constructor_channel_guard.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_event_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_domain_query_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_domain_query_utils.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_projection_path_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_host_spawn_literal_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_identifier_slot_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_call_inline_policy.c \
                        $(CODEGEN_DIR)/llvm/llvm_member_call_emit.c \
                   $(CODEGEN_DIR)/llvm/llvm_member_call_specialize.c \
                   $(CODEGEN_DIR)/llvm/llvm_generic_method_specialization.c \
                        $(CODEGEN_DIR)/llvm/llvm_member_call_support.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_intent_observability_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_log_calls.c \
                        $(CODEGEN_DIR)/llvm/expression/math_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_member_access.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_member_lvalue.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_rc_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_result_option_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_scalar_core.c \
                        $(CODEGEN_DIR)/llvm/llvm_callable_signature.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_unary_core.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_slot_device_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_slot_runtime_utils.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_spawn_names.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_spawn_generic.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_spawn_call_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_spawn_worker_boundary.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_stdlib_scalar_io_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_string_coerce.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_task_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_task_channel_policy.c \
                        $(CODEGEN_DIR)/llvm/llvm_expr_task_channel_calls.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_block.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_emit_support.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_defer_scope.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_array_type_infer.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_infer.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_infer_call.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_source_local_fallback.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_infer_nominal.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_infer_await.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_infer_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_callable.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_lambda_type.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_collection_policy.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_collections.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_slots.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_resources.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_names.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_let_with.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_destructure.c \
                        $(CODEGEN_DIR)/llvm/llvm_mir_destructure_results.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_with.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_loop_match.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_match.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_async.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_join.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_join_chunk.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_join_capture.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_join_result.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_select.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_parallel_names.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_type_render.c \
                        $(CODEGEN_DIR)/llvm/llvm_stmt_zone_action.c \
                        $(CODEGEN_DIR)/llvm/llvm_decl.c \
                        $(CODEGEN_DIR)/llvm/llvm_decl_authority.c \
                        $(CODEGEN_DIR)/llvm/llvm_decl_routines.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_method_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_method_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_event.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_lookup.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_runtime_facts.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_projection_count.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_projection_value_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_projection_sync_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_projection_sync_body_helpers.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_role_lookup.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_role_emit.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_sync_frontier.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_zone_frontier_state.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_zone_sync.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_zone_sync_clauses.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_zone_sync_relations.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_zone_bind_lowering.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_world_sync_directives.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_world_frontier_derived.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_world_frontier.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_world_frontier_zones.c \
                        $(CODEGEN_DIR)/llvm/llvm_domain_world_sync.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_forward.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_forward_ability.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_forward_role.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_struct_fields.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_struct_register.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain_struct_register_fields.c \
                         $(CODEGEN_DIR)/llvm/llvm_domain.c
  RUNTIME_LIB_SOURCES  = $(RUNTIME_DIR)/pgy_runtime_lib.c
  LLVM_BACKEND_OBJECTS = $(LLVM_BACKEND_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
  RUNTIME_LIB_OBJECTS  = $(RUNTIME_LIB_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
else
  LLVM_BACKEND_OBJECTS =
  RUNTIME_LIB_OBJECTS  =
endif

# Test & driver sources
MAIN_SOURCE             = $(SRC_DIR)/main.c
PARSER_TEST_SOURCE      = $(SRC_DIR)/test_parser.c
TEST_DATASTRUCTURES_SRC = $(SRC_DIR)/test_datastructures.c
TEST_SECURITY_SRC       = $(SRC_DIR)/test_security.c
TEST_SEMANTIC_SRC       = $(SRC_DIR)/test_semantic.c
TEST_TRANSPILE_SRC      = $(SRC_DIR)/test_transpile.c
TEST_MEMORY_SRC         = $(SRC_DIR)/test_memory_layout.c
TEST_ABI_SRC            = $(SRC_DIR)/test_abi_spec.c
TEST_ABI_PIPELINE_SRC   = $(SRC_DIR)/test_abi_pipeline.c
TEST_CONCURRENCY_SRC    = $(SRC_DIR)/test_concurrency.c
TEST_DIR_SRC            = $(SRC_DIR)/test_dir.c
TEST_AIR_SRC            = $(SRC_DIR)/test_air.c
TEST_RIR_SRC            = $(SRC_DIR)/test_rir.c
TEST_MIR_SRC            = $(SRC_DIR)/test_mir.c
TEST_HIR_SRC            = $(SRC_DIR)/test_hir.c
DRIVER_SRC              = $(SRC_DIR)/pgy_driver.c \
                          $(COMPILER_DIR)/driver_option_owner.c
LSP_SRC                 = $(SRC_DIR)/lsp/pgy_lsp.c \
                          $(SRC_DIR)/lsp/pgy_lsp_protocol.c \
                          $(SRC_DIR)/lsp/pgy_lsp_features.c \
                          $(SRC_DIR)/lsp/pgy_lsp_hover.c \
                          $(SRC_DIR)/lsp/pgy_lsp_diagnostics.c \
                          $(SRC_DIR)/lsp/pgy_lsp_self_host.c

# -----------------------------------------------------------------
# Object files
# -----------------------------------------------------------------
COMMON_OBJECTS   = $(COMMON_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
LEXER_OBJECTS    = $(LEXER_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
PARSER_OBJECTS   = $(PARSER_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
RUNTIME_OBJECTS  = $(RUNTIME_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
ifneq ($(ENABLE_ASM_FASTPATH),1)
RUNTIME_ASM_OBJECTS =
else ifeq ($(NASM),)
RUNTIME_ASM_OBJECTS =
else
RUNTIME_ASM_OBJECTS = $(RUNTIME_ASM_SOURCES:$(SRC_DIR)/%.s=$(BUILD_DIR)/%.o)
endif
SEMANTIC_OBJECTS = $(SEMANTIC_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
CODEGEN_OBJECTS  = $(CODEGEN_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
COMPILER_OBJECTS = $(COMPILER_SOURCES:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)

BUILD_SOURCE_INVENTORY_SOURCES = \
                   $(COMMON_SOURCES) \
                   $(LEXER_SOURCES) \
                   $(PARSER_SOURCES) \
                   $(RUNTIME_SOURCES) \
                   $(SEMANTIC_SOURCES) \
                   $(CODEGEN_SOURCES) \
                   $(COMPILER_SOURCES) \
                   $(LLVM_BACKEND_SOURCES) \
                   $(RUNTIME_LIB_SOURCES) \
                   $(MAIN_SOURCE) \
                   $(PARSER_TEST_SOURCE) \
                   $(TEST_DATASTRUCTURES_SRC) \
                   $(TEST_SECURITY_SRC) \
                   $(TEST_SEMANTIC_SRC) \
                   $(TEST_TRANSPILE_SRC) \
                   $(TEST_MEMORY_SRC) \
                   $(TEST_ABI_SRC) \
                   $(TEST_ABI_PIPELINE_SRC) \
                   $(TEST_CONCURRENCY_SRC) \
                   $(TEST_DIR_SRC) \
                   $(TEST_AIR_SRC) \
                   $(TEST_RIR_SRC) \
                   $(TEST_MIR_SRC) \
                   $(TEST_HIR_SRC) \
                   $(DRIVER_SRC) \
                   $(LSP_SRC)

BUILD_CONTRACT_INVENTORY_FILES = \
                   $(RUNTIME_DIR)/pgy_runtime_lib_array_map_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_channel_int_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_channel_string_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_channel_string_result_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_device_slot_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_dir_walk_core.h \
                   $(RUNTIME_DIR)/pgy_runtime_dir_walk_inline.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_dir_walk_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_io_string_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_string_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_process_args_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_process_exit.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_qubit_state_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_array_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_collection_common_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_map_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_map_string_value_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_map_key_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_map_key_string_value_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_queue_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_raw_set_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_intent_active_index_exports.c \
                   $(RUNTIME_DIR)/pgy_runtime_lib_intent_trace_events_exports.c \
                   $(RUNTIME_DIR)/pgy_runtime_lib_mir_trace_exports.c \
                   $(RUNTIME_DIR)/pgy_runtime_lib_set_intent_trace_exports.c \
                   $(RUNTIME_DIR)/pgy_runtime_lib_secure_slot_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_lib_text_builder_exports.h \
                   $(RUNTIME_DIR)/pgy_runtime_text_builder_inline.h \
                   tests/repo/build_source_inventory_smoke.sh \
                   tests/repo/dogfood_webgl_smoke.sh \
                   tests/backend/wasm_backend_parity_smoke.sh \
                   tests/runtime/runtime_frontier_policy_smoke.sh

MAIN_OBJECT            = $(BUILD_DIR)/main.o
PARSER_TEST_OBJECT     = $(BUILD_DIR)/test_parser.o
TEST_DATASTRUCTURES_OBJ = $(BUILD_DIR)/test_datastructures.o
TEST_SECURITY_OBJ      = $(BUILD_DIR)/test_security.o
TEST_SEMANTIC_OBJ      = $(BUILD_DIR)/test_semantic.o
TEST_TRANSPILE_OBJ     = $(BUILD_DIR)/test_transpile.o
TEST_MEMORY_OBJ        = $(BUILD_DIR)/test_memory_layout.o
TEST_ABI_OBJ           = $(BUILD_DIR)/test_abi_spec.o
TEST_ABI_PIPELINE_OBJ  = $(BUILD_DIR)/test_abi_pipeline.o
TEST_CONCURRENCY_OBJ   = $(BUILD_DIR)/test_concurrency.o
TEST_DIR_OBJ           = $(BUILD_DIR)/test_dir.o
TEST_AIR_OBJ           = $(BUILD_DIR)/test_air.o
TEST_RIR_OBJ           = $(BUILD_DIR)/test_rir.o
TEST_MIR_OBJ           = $(BUILD_DIR)/test_mir.o
TEST_HIR_OBJ           = $(BUILD_DIR)/test_hir.o
DRIVER_OBJ             = $(DRIVER_SRC:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)
LSP_OBJECTS            = $(LSP_SRC:$(SRC_DIR)/%.c=$(BUILD_DIR)/%.o)

# Common frontend objects used by many targets
FRONTEND_OBJECTS = $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) \
                   $(SEMANTIC_OBJECTS) $(CODEGEN_OBJECTS) $(COMPILER_OBJECTS) \
                   $(LLVM_BACKEND_OBJECTS) $(RUNTIME_LIB_OBJECTS)
SEMANTIC_LINK_SUPPORT = $(BUILD_DIR)/compiler/import_stack.o \
                        $(BUILD_DIR)/compiler/import_resolver.o \
                        $(BUILD_DIR)/compiler/import_resolver_program_load.o \
                        $(BUILD_DIR)/compiler/import_resolver_paths.o \
                        $(BUILD_DIR)/compiler/module_normalizer.o \
                        $(BUILD_DIR)/compiler/module_normalizer_refs.o \
                        $(BUILD_DIR)/compiler/module_normalizer_domain_refs.o \
                        $(BUILD_DIR)/compiler/module_normalizer_scope.o \
                        $(BUILD_DIR)/compiler/module_normalizer_shadow.o \
                        $(BUILD_DIR)/compiler/decl_field_model.o \
                        $(BUILD_DIR)/compiler/path_utils.o
DIR_CORE_OBJECTS = $(BUILD_DIR)/compiler/dir.o \
                   $(BUILD_DIR)/compiler/dir/dir_storage.o \
                   $(BUILD_DIR)/compiler/dir/dir_collect.o \
                   $(BUILD_DIR)/compiler/dir/dir_collect_intent.o \
                   $(BUILD_DIR)/compiler/dir/dir_collect_domain.o \
                   $(BUILD_DIR)/compiler/dir/dir_validate.o \
                   $(BUILD_DIR)/compiler/dir/dir_validate_domain_topology.o \
                   $(BUILD_DIR)/compiler/dir/dir_validate_domain_runtime.o \
                   $(BUILD_DIR)/compiler/dir/dir_validate_intent.o
HIR_CORE_OBJECTS = $(BUILD_DIR)/compiler/hir/hir_analysis.o \
                   $(BUILD_DIR)/compiler/hir/hir_cfg.o \
                   $(BUILD_DIR)/compiler/hir/hir_cfg_phi.o \
                   $(BUILD_DIR)/compiler/hir/hir_lower_cfg_blocks.o \
                   $(BUILD_DIR)/compiler/hir/hir_lower_cfg.o \
                   $(BUILD_DIR)/compiler/hir/hir_lower_intent_cfg.o \
                   $(BUILD_DIR)/compiler/hir/hir_routine_cfg.o \
                   $(BUILD_DIR)/compiler/hir/hir_callgraph.o \
                   $(BUILD_DIR)/compiler/hir/hir_nominal_layer_capacity.o \
                   $(BUILD_DIR)/compiler/hir/hir_intent_using.o \
                   $(BUILD_DIR)/compiler/hir/hir_semantic_fact_projection.o \
                   $(BUILD_DIR)/compiler/hir/hir_domain_runtime_fact_projection.o \
                   $(BUILD_DIR)/compiler/collection_owned_local_transition_owner.o \
                   $(BUILD_DIR)/compiler/hir/hir_collection_owned_local_transition_adapter.o \
                   $(BUILD_DIR)/compiler/hir/hir_collection_source_execution.o \
                   $(BUILD_DIR)/compiler/hir/hir_region_escape_facts.o \
                   $(BUILD_DIR)/compiler/hir/hir_region_escape_validate.o \
                   $(BUILD_DIR)/compiler/hir.o \
                   $(BUILD_DIR)/compiler/hir/hir_iteration_flow_facts.o \
                   $(BUILD_DIR)/compiler/hir/hir_destructure_type_facts.o \
                   $(BUILD_DIR)/compiler/hir/hir_routines.o \
                   $(BUILD_DIR)/compiler/hir/hir_destroy.o \
                   $(BUILD_DIR)/compiler/hir/hir_public.o \
                   $(BUILD_DIR)/compiler/hir/hir_validate.o
RIR_CORE_OBJECTS = $(BUILD_DIR)/compiler/rir.o \
                   $(BUILD_DIR)/compiler/io_boundary_builtin.o \
                   $(BUILD_DIR)/compiler/rir/rir_names.o \
                    $(BUILD_DIR)/compiler/rir/rir_public_surface.o \
                    $(BUILD_DIR)/compiler/rir/rir_validation.o \
                    $(BUILD_DIR)/compiler/rir/rir_validation_dir.o \
                    $(BUILD_DIR)/compiler/rir/rir_flow_state.o \
                    $(BUILD_DIR)/compiler/rir/rir_flow.o \
                    $(BUILD_DIR)/compiler/rir/rir_flow_enrichment.o \
                    $(BUILD_DIR)/compiler/rir/rir_resource_flow_symbols.o \
                    $(BUILD_DIR)/compiler/rir/rir_dump_json.o \
                   $(BUILD_DIR)/compiler/rir/rir_facts.o \
                   $(BUILD_DIR)/compiler/rir/rir_scope_storage.o \
                   $(BUILD_DIR)/compiler/rir/rir_builder.o \
                   $(BUILD_DIR)/compiler/rir/rir_builder_walk.o \
                   $(BUILD_DIR)/compiler/rir/rir_builder_intent.o
# AIR consumers use MIR evidence and nominal ABI queries, so AIR_TEST and
# pgy-lsp link the canonical MIR_CORE_OBJECTS closure. Do not mirror a selective
# MIR object list here: it can omit producer-owned layout receipts after a
# header change. Keep comments OUT of a backslash-continued assignment; `#`
# would end the logical line and silently truncate every object after it.
AIR_CORE_OBJECTS = $(BUILD_DIR)/compiler/air/air_names.o \
                   $(BUILD_DIR)/compiler/air/air_drift.o \
                   $(BUILD_DIR)/compiler/io_boundary_builtin.o \
                   $(BUILD_DIR)/compiler/air.o \
                   $(BUILD_DIR)/compiler/air_program_access.o \
                   $(BUILD_DIR)/compiler/air/air_boundary.o \
                   $(BUILD_DIR)/compiler/air/air_boundary_walk.o \
                   $(BUILD_DIR)/compiler/air/air_dump.o \
                   $(BUILD_DIR)/compiler/air/air_dump_json.o \
                   $(BUILD_DIR)/compiler/air/air_vocabulary.o \
                   $(BUILD_DIR)/compiler/air/air_erasure_squiggle.o \
                   $(BUILD_DIR)/compiler/execution_lane.o \
                   $(BUILD_DIR)/compiler/air/air_execution_lane.o \
                   $(BUILD_DIR)/compiler/air/air_boundary_evidence_policy.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_node.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_ast.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_hir.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_mir.o \
                   $(BUILD_DIR)/compiler/air/air_intent_certificate.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_mir_facts.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_mir_pin.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_runtime.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_dag.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_rir.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_rir_match.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_rir_propagation.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_rir_boundary.o \
                   $(BUILD_DIR)/compiler/air/air_validate_global_evidence.o \
                   $(BUILD_DIR)/compiler/air/air_validate_boundary_summary.o \
                   $(BUILD_DIR)/compiler/air/air_validate_summary_counters.o \
                   $(BUILD_DIR)/compiler/air/air_validate_boundary_evidence.o \
                   $(BUILD_DIR)/compiler/air/air_validate_evidence.o \
                   $(BUILD_DIR)/compiler/air/air_validate.o \
                   $(BUILD_DIR)/compiler/air/air_validate_machine_layer.o \
                   $(BUILD_DIR)/compiler/air/air_verify_global.o \
                   $(BUILD_DIR)/compiler/air/air_verify.o \
                   $(BUILD_DIR)/compiler/air/air_verify_provenance.o \
                   $(BUILD_DIR)/compiler/air/air_evidence_certificate.o
MIR_CORE_OBJECTS = $(BUILD_DIR)/compiler/mir.o \
                   $(BUILD_DIR)/compiler/mir/mir_lower_declaration_inventory.o \
                   $(BUILD_DIR)/compiler/mir/mir_lower_request.o \
                   $(BUILD_DIR)/compiler/mir/mir_region_escape_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_hir_block_projection.o \
                   $(BUILD_DIR)/compiler/mir/mir_hir_fact_transfer.o \
                   $(BUILD_DIR)/compiler/mir/mir_hir_flow_fact_copy.o \
                   $(BUILD_DIR)/compiler/mir/mir_iteration_type_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_destructure_type_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_flow.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_runtime_abi.o \
                   $(BUILD_DIR)/compiler/mir/mir_timing.o \
                   $(BUILD_DIR)/compiler/mir/mir_parallel_capture_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_generic_method_specialization.o \
                   $(BUILD_DIR)/compiler/mir/mir_generic_method_specialization_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_branch_source_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_branch_case_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_branch_collection_transitions.o \
                   $(BUILD_DIR)/compiler/mir/mir_collection_owned_birth.o \
                   $(BUILD_DIR)/compiler/mir/mir_collection_deferred_retirements.o \
                   $(BUILD_DIR)/compiler/mir/mir_collection_transition_validation.o \
                   $(BUILD_DIR)/compiler/mir/mir_loop_bindings.o \
                   $(BUILD_DIR)/compiler/mir/mir_loop_collection_cleanup.o \
                   $(BUILD_DIR)/compiler/mir/mir_loop_collection_cleanup_synthesis.o \
                   $(BUILD_DIR)/compiler/mir/mir_inout_member_copyout_owner.o \
                   $(BUILD_DIR)/compiler/mir/mir_speculation_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_signature_metadata.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_provenance.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_shape.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_lifecycle_shape.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_node_name.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_types.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_types_capture.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_type_shape.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_expr_binding_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_expr_call_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_local_expr_types.o \
                   $(BUILD_DIR)/compiler/mir/mir_source_inventory_build.o \
                   $(BUILD_DIR)/compiler/mir/mir_names.o \
                   $(BUILD_DIR)/compiler/mir/mir_lifecycle.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_collection_facts.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_value_release.o \
                   $(BUILD_DIR)/compiler/mir/map-storage-birth-proof.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_local_ref.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_intent_execution.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_decl.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_domain_topology.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_dump_domain_runtime.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_expression_graph_materialize.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_expression_graph.o \
                   $(BUILD_DIR)/compiler/mir/mir_json_generic_method_specialization.o \
                   $(BUILD_DIR)/compiler/mir/mir_base_helpers.o \
                   $(BUILD_DIR)/compiler/mir/mir_program_inventory.o \
                   $(BUILD_DIR)/compiler/mir/mir_public_surface.o \
                   $(BUILD_DIR)/compiler/mir/mir_lower_population.o \
                   $(BUILD_DIR)/compiler/mir/mir_resource_runtime_population.o \
                   $(BUILD_DIR)/compiler/mir/mir_program_fact_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_program_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_call_fact.o \
                   $(BUILD_DIR)/compiler/mir/mir_validation.o \
                   $(BUILD_DIR)/compiler/mir/mir_cleanup_fact_names.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_pin.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_cleanup_fact.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_roots.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_cleanup_roots.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_cleanup_root_membership.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_edges.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_cfg_contract_validate_cleanup.o \
                   $(BUILD_DIR)/compiler/mir/mir_abi_layout.o \
                   $(BUILD_DIR)/compiler/mir/mir_nominal_abi_layout.o \
                   $(BUILD_DIR)/compiler/machine_layer_manifest.o \
                   $(BUILD_DIR)/compiler/mir/mir_machine_layer.o \
                   $(BUILD_DIR)/compiler/mir/mir_abi_resource_runtime.o \
                   $(BUILD_DIR)/compiler/mir/mir_abi_resource_runtime_constructed.o \
                   $(BUILD_DIR)/compiler/mir/mir_abi_resource_runtime_mir.o \
                   $(BUILD_DIR)/compiler/mir/mir_text_builder_abi.o \
                   $(BUILD_DIR)/compiler/mir/mir_surface_usage.o \
                   $(BUILD_DIR)/compiler/mir/mir_domain_topology.o \
                   $(BUILD_DIR)/compiler/mir/mir_domain_runtime.o \
                   $(BUILD_DIR)/compiler/mir/mir_fact_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_fact_surface_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_fact_surface_validate_resource.o \
                   $(BUILD_DIR)/compiler/mir/mir_fact_terminator_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_ability_ref.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_authority.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_generic_metadata.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_refresh.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_zone_state.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_world_directive.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_world_directive_access.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_world_directive_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_world_state.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_zone_state_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_world_state_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_shape.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_field_claim_abi.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_fields.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_variants.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_role_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_shape_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_method_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_access.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_zone_access.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_header_methods.o \
                   $(BUILD_DIR)/compiler/mir/mir_decl_headers.o \
                   $(BUILD_DIR)/compiler/mir/mir_stmt_population.o \
                   $(BUILD_DIR)/compiler/mir/mir_stmt_population_resource_ops.o \
                   $(BUILD_DIR)/compiler/mir/mir_stmt_population_source.o \
                   $(BUILD_DIR)/compiler/mir/mir_stmt_source_inventory.o \
                   $(BUILD_DIR)/compiler/mir/mir_stmt_source.o \
                   $(BUILD_DIR)/compiler/mir/mir_non_cfg_stmt_population.o \
                   $(BUILD_DIR)/compiler/mir/mir_ssa_rename.o \
                   $(BUILD_DIR)/compiler/mir/mir_ssa_use_edges.o \
                   $(BUILD_DIR)/compiler/mir/mir_liveness_dce.o \
                   $(BUILD_DIR)/compiler/mir/mir_liveness_summary.o \
                   $(BUILD_DIR)/compiler/mir/mir_dce.o \
                   $(BUILD_DIR)/compiler/mir/mir_cleanup.o \
                   $(BUILD_DIR)/compiler/mir/mir_string_result.o \
                   $(BUILD_DIR)/compiler/mir/mir_string_result_local.o \
                   $(BUILD_DIR)/compiler/mir/mir_string_leaves.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_flow.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_names.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_read.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_expr.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_object.o \
                   $(BUILD_DIR)/compiler/mir/mir_object_storage.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_calls.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_makers.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_give.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_take.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_mention.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_fields.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_look.o \
                   $(BUILD_DIR)/compiler/mir/mir_storage_type.o \
                   $(BUILD_DIR)/compiler/mir/mir_value_release_uses.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent_step_emit.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent_execution_graph.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent_execution.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent_execution_validate.o \
                   $(BUILD_DIR)/compiler/mir/mir_intent_fact.o \
                   $(BUILD_DIR)/compiler/mir/mir_type_helpers.o

ALL_BUILD_OBJECTS = $(sort \
                   $(FRONTEND_OBJECTS) \
                   $(MAIN_OBJECT) \
                   $(PARSER_TEST_OBJECT) \
                   $(TEST_DATASTRUCTURES_OBJ) \
                   $(TEST_SECURITY_OBJ) \
                   $(TEST_SEMANTIC_OBJ) \
                   $(TEST_TRANSPILE_OBJ) \
                   $(TEST_MEMORY_OBJ) \
                   $(TEST_ABI_OBJ) \
                   $(TEST_ABI_PIPELINE_OBJ) \
                   $(TEST_CONCURRENCY_OBJ) \
                   $(TEST_DIR_OBJ) \
                   $(TEST_AIR_OBJ) \
                   $(TEST_RIR_OBJ) \
                   $(TEST_MIR_OBJ) \
                   $(TEST_HIR_OBJ) \
                   $(DRIVER_OBJ) \
                   $(LSP_OBJECTS) \
                   $(SEMANTIC_LINK_SUPPORT) \
                   $(DIR_CORE_OBJECTS) \
                   $(HIR_CORE_OBJECTS) \
                   $(RIR_CORE_OBJECTS) \
                   $(AIR_CORE_OBJECTS) \
                   $(MIR_CORE_OBJECTS) \
                   $(RUNTIME_ASM_OBJECTS))
define pgy_clean_build_artifacts
$(BASH) -c "if [ -d '$(BUILD_DIR)' ]; then find '$(BUILD_DIR)' -type f \( -name '*.o' -o -name '*.d' \) -delete; fi"
endef
ALL_DEP_FILES = $(ALL_BUILD_OBJECTS:.o=.d) $(BUILD_DIR)/tests/readonly_map_query_fact_phase_unit.d $(BUILD_DIR)/tests/flow_rows_check_memo_unit.d $(BUILD_DIR)/tests/flow_closure_worklist_unit.d $(BUILD_DIR)/tests/collection_owned_local_transition_unit.d
ALL_DEP_FILES += $(LANDING_ALLOC_TEST_OBJECTS:.o=.d) $(BUILD_DIR)/tests/ownership_landing_allocation_unit.d
ALL_DEP_FILES += $(RIR_PARAM_TEXT_ALLOC_OBJECTS:.o=.d) $(BUILD_DIR)/tests/rir_parameter_text_lifetime_unit.d
ALL_DEP_FILES += $(BUILD_DIR)/tests/native_option_registry_context.d $(BUILD_DIR)/tests/native_option_specialization_allocation_unit.d
ALL_DEP_FILES += $(BUILD_DIR)/tests/module_source_snapshot_unit.d
ALL_DEP_FILES += $(BUILD_DIR)/tests/driver_diag_identity_unit.d
ALL_DEP_FILES += $(BUILD_DIR)/tests/lsp_air_authority_probe.d
ifeq ($(LLVM_ENABLED),1)
ALL_DEP_FILES += $(BUILD_DIR)/tests/llvm_map_receiver_metadata_unit.d
endif

# -----------------------------------------------------------------
# Executables
# -----------------------------------------------------------------
LEXER_TEST          = $(BIN_DIR)/lexer_test$(EXEEXT)
PARSER_TEST         = $(BIN_DIR)/test_parser$(EXEEXT)
DATASTRUCTURES_TEST = $(BIN_DIR)/test_datastructures$(EXEEXT)
SECURITY_TEST       = $(BIN_DIR)/test_security$(EXEEXT)
SEMANTIC_TEST       = $(BIN_DIR)/test_semantic$(EXEEXT)
TRANSPILE_TEST      = $(BIN_DIR)/test_transpile$(EXEEXT)
MEMORY_TEST         = $(BIN_DIR)/test_memory_layout$(EXEEXT)
ABI_TEST            = $(BIN_DIR)/test_abi_spec$(EXEEXT)
ABI_PIPELINE_TEST   = $(BIN_DIR)/test_abi_pipeline$(EXEEXT)
CONCURRENCY_TEST    = $(BIN_DIR)/test_concurrency$(EXEEXT)
DIR_TEST            = $(BIN_DIR)/test_dir$(EXEEXT)
AIR_TEST            = $(BIN_DIR)/test_air$(EXEEXT)
RIR_TEST            = $(BIN_DIR)/test_rir$(EXEEXT)
MIR_TEST            = $(BIN_DIR)/test_mir$(EXEEXT)
HIR_TEST            = $(BIN_DIR)/test_hir$(EXEEXT)
TARGET_CAPABILITY_TEST = $(BIN_DIR)/test_target_capability_contract$(EXEEXT)
MACHINE_LAYER_MANIFEST_TEST = $(BIN_DIR)/test_machine_layer_manifest$(EXEEXT)
PGY                 = $(BIN_DIR)/pgy$(EXEEXT)
PGY_LSP             = $(BIN_DIR)/pgy-lsp$(EXEEXT)
SELF_HOST_DRIVER    = $(BIN_DIR)/pgy-self-driver$(EXEEXT)
SELF_HOST_LSP       = $(BIN_DIR)/pgy-self-lsp$(EXEEXT)
# An admitted same-run toolchain (PGY_SELF_HOST_COMPILER_ADMITTED=1, see
# self-host-compiler below) stays where the CI job downloaded it. A step that
# scopes BIN_DIR still links its own launcher there, but its self-host
# siblings are the admitted ones; nothing in that job rebuilds them.
ifeq ($(PGY_SELF_HOST_COMPILER_ADMITTED),1)
SELF_HOST_DRIVER    = $(REPO_BIN_DIR)/pgy-self-driver$(EXEEXT)
SELF_HOST_LSP       = $(REPO_BIN_DIR)/pgy-self-lsp$(EXEEXT)
endif
ifeq ($(EXEEXT),.exe)
RUNTIME_OBJ_EXT := .obj
else
RUNTIME_OBJ_EXT := .o
endif
ABI_PERF_RUNTIME_RELEASE_OBS0 = $(TMPDIR)/pgy_runtime_cache_release_obs0$(RUNTIME_OBJ_EXT)
ABI_PERF_RUNTIME_RELEASE_OBS1 = $(TMPDIR)/pgy_runtime_cache_release_obs1$(RUNTIME_OBJ_EXT)
ifneq ($(LLD),)
ABI_PERF_LINKER_ENV = PGY_USE_LLD=1
else
ABI_PERF_LINKER_ENV =
endif

# -----------------------------------------------------------------
# Default target - build one coherent user-facing installation. The public
# launcher delegates ordinary source compilation to its sibling self-host
# driver, so installing only pgy/pgy-lsp would create a toolchain that is born
# unusable. Test binaries remain explicit through all-with-tests / test-*.
# -----------------------------------------------------------------
all: $(PGY) $(PGY_LSP) self-host-compiler self-host-lsp

compiler: $(PGY)

# A CI job that downloaded the toolchain its workflow's toolchain job built
# exports PGY_SELF_HOST_COMPILER_ADMITTED=1 (scripts/ci_push_linux_steps.sh,
# scripts/ci_linux_steps.sh). There the toolchain is admitted, never rebuilt: a
# rebuild spent 13-16 minutes of a 30-minute shard and replaced the pair the
# job had just admitted. The launcher it checks is the repo one, because a
# step with a scoped BIN_DIR links its own launcher next to the admitted pair.
ifeq ($(PGY_SELF_HOST_COMPILER_ADMITTED),1)
self-host-compiler:
	@test -x "$(REPO_BIN_DIR)/pgy$(EXEEXT)" && test -x "$(SELF_HOST_DRIVER)" && \
		test -s "$(SELF_HOST_DRIVER).machine-layer-manifest.json" || \
		{ echo "self-host-compiler: the admitted compiler pair is incomplete" >&2; exit 1; }

self-host-lsp:
	@test -x "$(SELF_HOST_LSP)" || \
		{ echo "self-host-lsp: the admitted toolchain has no self-host LSP: $(SELF_HOST_LSP)" >&2; exit 1; }
else
self-host-compiler: self-host-codegen-bootstrap-seed-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		PGY_SELFHOST_CC="$(CC)" \
		"$(BASH)" tests/self_hosted/parity/driver/self_host_compiler_build.sh

self-host-lsp: self-host-codegen-bootstrap-seed-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_LSP_BIN="$(abspath $(SELF_HOST_LSP))" \
		PGY_SELFHOST_CC="$(CC)" \
		"$(BASH)" tests/self_hosted/parity/driver/self_host_lsp_build.sh
endif

dev-compiler:
	$(MAKE) -j$(PGY_DEV_COMPILER_JOBS) LLVM_ENABLED=0 PGY_DEBUG_SYMBOLS=0 BUILD_DIR=build-dev BIN_DIR=bin-dev compiler

FRONTEND_TEST_BINARIES = $(LEXER_TEST) $(PARSER_TEST) $(DATASTRUCTURES_TEST) \
	$(SECURITY_TEST) $(SEMANTIC_TEST) $(TRANSPILE_TEST) $(MEMORY_TEST) \
	$(ABI_TEST) $(ABI_PIPELINE_TEST) $(CONCURRENCY_TEST) $(DIR_TEST) \
	$(AIR_TEST) $(RIR_TEST) $(MIR_TEST) $(HIR_TEST)

all-with-tests: $(PGY) $(PGY_LSP) $(FRONTEND_TEST_BINARIES)

# Under the default BIN_DIR the repo launcher is $(PGY) itself, which has no
# rule under its absolute name: only a scoped BIN_DIR adds a copy of it.
PGY_REPO_LAUNCHER = $(filter-out $(abspath $(PGY)),$(REPO_BIN_DIR)/pgy$(EXEEXT))
ifeq ($(EXEEXT),.exe)
pgy: $(PGY) $(PGY_REPO_LAUNCHER)
else
pgy: $(PGY) $(PGY_REPO_LAUNCHER) $(REPO_BIN_DIR)/pgy.exe
endif
llvm:
	$(MAKE) LLVM_ENABLED=1 all

# Generate the LLVM runtime bitcode that the --backend=llvm runtime-inliner
# consumes (see PGY_RUNTIME_LIB_BC). Requires clang matching the linked libLLVM;
# the artifact is machine-local and gitignored (it bakes absolute paths), so
# regenerate it after a runtime change. A missing .bc is a silent no-op, so this
# target is optional -- it only unlocks the LLVM runtime-inlining speedup.
runtime-bc:
	"$(BASH)" scripts/build_runtime_bc.sh

# -----------------------------------------------------------------
# Build rules
# -----------------------------------------------------------------

# MSYS rewrites POSIX paths in command-line arguments before a native Windows
# tool sees them, but it cannot reach inside an @response file. With an absolute
# MSYS BUILD_DIR the objects land on disk and ld.exe still reports "cannot find"
# for every one of them. The fixup is inert without cygpath, so it is a no-op on
# Linux, macOS, and for relative BUILD_DIRs.
PGY_LINK_RSP_FIXUP = "$(BASH)" scripts/link_response_native_paths.sh
ifneq ($(filter 3.%,$(MAKE_VERSION)),)
define pgy_link
@printf '%s\n' $^ > "$(BUILD_DIR)/$(notdir $@).rsp"
@$(PGY_LINK_RSP_FIXUP) "$(BUILD_DIR)/$(notdir $@).rsp"
$(CC) $(CFLAGS) -o $@ @$(BUILD_DIR)/$(notdir $@).rsp $(1)
@rm -f "$(BUILD_DIR)/$(notdir $@).rsp"
endef
else
define pgy_link
$(file >$(BUILD_DIR)/$(notdir $@).rsp,$^)
@$(PGY_LINK_RSP_FIXUP) "$(BUILD_DIR)/$(notdir $@).rsp"
$(CC) $(CFLAGS) -o $@ @$(BUILD_DIR)/$(notdir $@).rsp $(1)
@rm -f "$(BUILD_DIR)/$(notdir $@).rsp"
endef
endif

# pgy compiler driver. The launcher of an admitted toolchain (see
# self-host-compiler) is checked, never relinked: a gate in that job runs the
# launcher the toolchain job built. A scoped BIN_DIR still links its own.
ifeq ($(PGY_SELF_HOST_COMPILER_ADMITTED)|$(abspath $(PGY)),1|$(abspath $(REPO_BIN_DIR)/pgy$(EXEEXT)))
$(PGY):
	@test -x "$@" || { echo "pgy: the admitted toolchain has no launcher: $@" >&2; exit 1; }
else
$(PGY): $(FRONTEND_OBJECTS) $(DRIVER_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)
endif

ifneq ($(abspath $(PGY)),$(abspath $(REPO_BIN_DIR)/pgy$(EXEEXT)))
$(REPO_BIN_DIR)/pgy$(EXEEXT): $(PGY) | $(REPO_BIN_DIR)
	@cp -f "$<" "$@"
endif

ifneq ($(EXEEXT),.exe)
# Always keep bin/pgy.exe in sync with the canonical $(PGY) build, even on
# hosts where EXEEXT is empty (e.g. WSL building for Windows-side workflows).
# Without this, PowerShell-launched commands silently use a stale .exe and the
# semantic/codegen behavior diverges from the freshly built binary. Listed as
# dev pain point #1 in memory: project_dev_pain_points.md.
ifneq ($(abspath $(PGY)),$(abspath $(REPO_BIN_DIR)/pgy.exe))
$(REPO_BIN_DIR)/pgy.exe: $(PGY) | $(REPO_BIN_DIR)
	@cp -f "$<" "$@"
endif
endif

# Lexer smoke-test (original main.c)
$(LEXER_TEST): $(BUILD_DIR)/common/arena.o $(LEXER_OBJECTS) $(MAIN_OBJECT) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,)

# Parser test
$(PARSER_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) \
                $(BUILD_DIR)/semantic/callable_contract_vocabulary.o \
                $(PARSER_TEST_OBJECT) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,)

# Data structures test
$(DATASTRUCTURES_TEST): $(BUILD_DIR)/runtime/slot_pool.o \
                         $(BUILD_DIR)/runtime/slot_pool_linked_list.o \
                         $(BUILD_DIR)/runtime/slot_pool_perf.o \
                         $(TEST_DATASTRUCTURES_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# Security test
$(SECURITY_TEST): $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS) \
                   $(TEST_SECURITY_OBJ) | check-security-toolchain $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
ifeq ($(EXEEXT),.exe)
	$(call pgy_link,$(THREAD_LINK_LIB) -lbcrypt -ladvapi32 -liphlpapi)
else
	$(call pgy_link,$(THREAD_LINK_LIB) -lssl -lcrypto)
endif

# Shared operator vocabulary, independent of frontend/backend construction.
ALL_DEP_FILES += $(BUILD_DIR)/tests/operator_overload_rules_unit.d
$(BUILD_DIR)/tests/operator_overload_rules_unit.o: tests/semantic/operator_overload_rules_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/operator_overload_rules_unit$(EXEEXT): $(BUILD_DIR)/semantic/operator_overload_rules.o $(BUILD_DIR)/tests/operator_overload_rules_unit.o | $(BIN_DIR)
	$(call pgy_link,)

.PHONY: operator-overload-rules-test
operator-overload-rules-test: $(BIN_DIR)/operator_overload_rules_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/operator_overload_rules_unit$(EXEEXT))

.PHONY: operator-overload-rules-test-smoke
operator-overload-rules-test-smoke: $(PGY) operator-overload-rules-test
	python3 tests/language/operator_overload_rules_smoke.py --pgy "$(abspath $(PGY))" \
		--backends "$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)"

# Semantic analyzer test
$(SEMANTIC_TEST): $(FRONTEND_OBJECTS) $(TEST_SEMANTIC_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

$(BUILD_DIR)/tests/readonly_map_query_fact_phase_unit.o: tests/semantic/readonly_map_query_fact_phase_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/readonly_map_query_fact_phase_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/readonly_map_query_fact_phase_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: readonly-map-query-fact-phase-test
readonly-map-query-fact-phase-test: $(BIN_DIR)/readonly_map_query_fact_phase_unit$(EXEEXT) ownership-landing-allocation-test module-source-snapshot-test
	$(call pgy_run_native,$(BIN_DIR)/readonly_map_query_fact_phase_unit$(EXEEXT))

# Fault injection stays in test-only objects; normal semantic/parser objects
# and the compiler's fatal AST-node allocation boundary are unchanged.
LANDING_ALLOC_FORMAL_STORE_OBJECTS = $(addsuffix .o,$(addprefix formal_string_store_landing_,owner candidates selection finalize select_owned))
LANDING_ALLOC_AST_IDENTITY_OBJECTS = ast_identity.o ast_identity_node.o ast_identity_api.o
LANDING_ALLOC_TEST_OBJECTS = $(addprefix $(BUILD_DIR)/tests/landing_alloc_,$(LANDING_ALLOC_AST_IDENTITY_OBJECTS) ast_constructors.o ast.o $(LANDING_ALLOC_FORMAL_STORE_OBJECTS))
LANDING_ALLOC_REPLACED_OBJECTS = $(addprefix $(BUILD_DIR)/,$(addprefix parser/,$(LANDING_ALLOC_AST_IDENTITY_OBJECTS)) parser/ast_constructors.o parser/ast.o $(addprefix semantic/,$(LANDING_ALLOC_FORMAL_STORE_OBJECTS)))
LANDING_ALLOC_TEST_DEFINES = -Dmalloc=pgy_landing_test_malloc -Drealloc=pgy_landing_test_realloc

$(addprefix $(BUILD_DIR)/tests/landing_alloc_,$(LANDING_ALLOC_AST_IDENTITY_OBJECTS)): $(BUILD_DIR)/tests/landing_alloc_%.o: $(SRC_DIR)/parser/%.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(LANDING_ALLOC_TEST_DEFINES) -Dcalloc=pgy_landing_test_calloc -c $< -o $@

$(BUILD_DIR)/tests/landing_alloc_ast_constructors.o: $(SRC_DIR)/parser/ast_constructors.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(LANDING_ALLOC_TEST_DEFINES) -c $< -o $@

$(BUILD_DIR)/tests/landing_alloc_ast.o: $(SRC_DIR)/parser/ast.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(LANDING_ALLOC_TEST_DEFINES) -c $< -o $@

$(BUILD_DIR)/tests/landing_alloc_formal_string_store_landing_%.o: $(SRC_DIR)/semantic/formal_string_store_landing_%.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(LANDING_ALLOC_TEST_DEFINES) -c $< -o $@

$(BUILD_DIR)/tests/ownership_landing_allocation_unit.o: tests/semantic/ownership_landing_allocation_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BIN_DIR)/ownership_landing_allocation_unit$(EXEEXT): $(filter-out $(LANDING_ALLOC_REPLACED_OBJECTS),$(FRONTEND_OBJECTS)) $(LANDING_ALLOC_TEST_OBJECTS) $(BUILD_DIR)/tests/ownership_landing_allocation_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: ownership-landing-allocation-test
ownership-landing-allocation-test: $(BIN_DIR)/ownership_landing_allocation_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/ownership_landing_allocation_unit$(EXEEXT))

$(BUILD_DIR)/tests/module_source_snapshot_unit.o: tests/compiler/module_source_snapshot_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/module_source_snapshot_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/module_source_snapshot_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: module-source-snapshot-test
module-source-snapshot-test: $(BIN_DIR)/module_source_snapshot_unit$(EXEEXT)
	PGY_MODULE_SOURCE_UNIT="$(abspath $(BIN_DIR)/module_source_snapshot_unit$(EXEEXT))" "$(BASH)" tests/ir/module_source_snapshot_smoke.sh

$(BUILD_DIR)/tests/driver_diag_identity_unit.o: tests/compiler/driver_diag_identity_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/driver_diag_identity_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/driver_diag_identity_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

# Diagnostic identity (code, stage, position) is producer data, never
# recovered from message text: CLI, LSP and the emitter's refusal.
.PHONY: diagnostic-identity-typed-test-smoke
diagnostic-identity-typed-test-smoke: $(PGY) $(PGY_LSP) $(BIN_DIR)/driver_diag_identity_unit$(EXEEXT)
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
		PGY_DRIVER_DIAG_IDENTITY_UNIT="$(abspath $(BIN_DIR)/driver_diag_identity_unit$(EXEEXT))" \
		"$(BASH)" tests/language/diagnostic_identity_typed_smoke.sh

$(BUILD_DIR)/tests/flow_rows_check_memo_unit.o: tests/semantic/flow_rows_check_memo_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/flow_rows_check_memo_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/flow_rows_check_memo_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: flow-rows-check-memo-test
flow-rows-check-memo-test: $(BIN_DIR)/flow_rows_check_memo_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/flow_rows_check_memo_unit$(EXEEXT))

$(BUILD_DIR)/tests/flow_closure_worklist_unit.o: tests/semantic/flow_closure_worklist_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/flow_closure_worklist_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/flow_closure_worklist_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: flow-closure-worklist-test
flow-closure-worklist-test: $(BIN_DIR)/flow_closure_worklist_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/flow_closure_worklist_unit$(EXEEXT))

ALL_DEP_FILES += $(BUILD_DIR)/tests/default_aggregate_copy_graph_unit.d
$(BUILD_DIR)/tests/default_aggregate_copy_graph_unit.o: tests/semantic/default_aggregate_copy_graph_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/default_aggregate_copy_graph_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/default_aggregate_copy_graph_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: default-aggregate-copy-graph-test
default-aggregate-copy-graph-test: $(BIN_DIR)/default_aggregate_copy_graph_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/default_aggregate_copy_graph_unit$(EXEEXT))

$(BUILD_DIR)/tests/collection_owned_local_transition_unit.o: tests/compiler/collection_owned_local_transition_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/collection_owned_local_transition_unit$(EXEEXT): $(BUILD_DIR)/compiler/collection_owned_local_transition_owner.o $(BUILD_DIR)/tests/collection_owned_local_transition_unit.o | $(BIN_DIR)
	$(call pgy_link,)

.PHONY: collection-owned-local-transition-test
collection-owned-local-transition-test: $(BIN_DIR)/collection_owned_local_transition_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/collection_owned_local_transition_unit$(EXEEXT))

ifeq ($(LLVM_ENABLED),1)
$(BUILD_DIR)/tests/llvm_map_receiver_metadata_unit.o: tests/compiler/llvm_map_receiver_metadata_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/llvm_map_receiver_metadata_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/llvm_map_receiver_metadata_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: llvm-map-receiver-metadata-test
llvm-map-receiver-metadata-test: $(BIN_DIR)/llvm_map_receiver_metadata_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/llvm_map_receiver_metadata_unit$(EXEEXT))
test-mir: llvm-map-receiver-metadata-test
endif

ifeq ($(LLVM_ENABLED),1)
ALL_DEP_FILES += $(BUILD_DIR)/tests/llvm_nested_array_clone_transport_unit.d

$(BUILD_DIR)/tests/llvm_nested_array_clone_transport_unit.o: tests/compiler/llvm_nested_array_clone_transport_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/llvm_nested_array_clone_transport_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/llvm_nested_array_clone_transport_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: nested-array-copy-test-smoke
nested-array-copy-test-smoke: $(PGY) $(BIN_DIR)/llvm_nested_array_clone_transport_unit$(EXEEXT)
	PGY_BIN="$(abspath $(PGY))" NESTED_ARRAY_CLONE_UNIT="$(abspath $(BIN_DIR)/llvm_nested_array_clone_transport_unit$(EXEEXT))" CC="$(CC)" "$(BASH)" tests/runtime/nested_array_copy_smoke.sh

nested-array-test-smoke: nested-array-copy-test-smoke
else
.PHONY: nested-array-copy-test-smoke
nested-array-copy-test-smoke:
	@echo "nested-array-copy-test-smoke requires LLVM_ENABLED=1 for its C/LLVM and transport checks" >&2
	@exit 1
endif

# C backend test
$(TRANSPILE_TEST): $(FRONTEND_OBJECTS) $(TEST_TRANSPILE_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

# Memory layout test (runtime-only, no frontend)
$(MEMORY_TEST): $(TEST_MEMORY_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,)

# ABI spec validation test (runtime-only, includes pgy_runtime.h for cross-check)
$(ABI_TEST): $(TEST_ABI_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,)

# ABI pipeline integration test (frontend + backend + produced binary)
$(ABI_PIPELINE_TEST): $(FRONTEND_OBJECTS) $(TEST_ABI_PIPELINE_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

# Concurrency runtime test
$(CONCURRENCY_TEST): $(TEST_CONCURRENCY_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# DIR lowering test
$(DIR_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(TEST_DIR_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# AIR synthesis, drift and certified MIR projection test
$(AIR_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS) $(MIR_CORE_OBJECTS) $(AIR_CORE_OBJECTS) \
             $(BUILD_DIR)/compiler/verified_projection_plan.o \
             $(BUILD_DIR)/compiler/verified_parallel_capture_plan.o \
             $(BUILD_DIR)/compiler/target_capability_contract.o \
             $(TEST_AIR_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# RIR lowering test
$(RIR_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS) $(TEST_RIR_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# Isolate recoverable owner allocation faults into test-only replacement objects.
RIR_PARAM_TEXT_ALLOC_OBJECTS = $(addprefix $(BUILD_DIR)/tests/rir_text_alloc_,arena.o rir_facts.o rir_scope_storage.o rir_resource_flow_symbols.o)
RIR_PARAM_TEXT_REPLACED = $(BUILD_DIR)/common/arena.o $(BUILD_DIR)/compiler/rir/rir_facts.o $(BUILD_DIR)/compiler/rir/rir_scope_storage.o $(BUILD_DIR)/compiler/rir/rir_resource_flow_symbols.o
RIR_PARAM_TEXT_DEFINES = -Dmalloc=pgy_rir_text_test_malloc -Dcalloc=pgy_rir_text_test_calloc -Drealloc=pgy_rir_text_test_realloc
$(BUILD_DIR)/tests/rir_text_alloc_arena.o: $(SRC_DIR)/common/arena.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(RIR_PARAM_TEXT_DEFINES) -c $< -o $@

$(addprefix $(BUILD_DIR)/tests/rir_text_alloc_,rir_facts.o rir_scope_storage.o): $(BUILD_DIR)/tests/rir_text_alloc_%.o: $(SRC_DIR)/compiler/rir/%.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) $(RIR_PARAM_TEXT_DEFINES) -c $< -o $@

# ResourceFlow copy uses a separate test-only fault switch so the parameter
# text allocation fault sequence above is unchanged.
$(BUILD_DIR)/tests/rir_text_alloc_rir_resource_flow_symbols.o: $(SRC_DIR)/compiler/rir/rir_resource_flow_symbols.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -Dmalloc=pgy_rir_resource_copy_test_malloc -Dcalloc=pgy_rir_resource_copy_test_calloc -c $< -o $@

$(BUILD_DIR)/tests/rir_parameter_text_lifetime_unit.o: tests/compiler/rir_parameter_text_lifetime_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BIN_DIR)/rir_parameter_text_lifetime_unit$(EXEEXT): $(filter-out $(RIR_PARAM_TEXT_REPLACED),$(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS)) $(RIR_PARAM_TEXT_ALLOC_OBJECTS) $(BUILD_DIR)/tests/rir_parameter_text_lifetime_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

.PHONY: rir-parameter-text-lifetime-test
rir-parameter-text-lifetime-test: $(BIN_DIR)/rir_parameter_text_lifetime_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/rir_parameter_text_lifetime_unit$(EXEEXT))

# MIR lowering test
$(MIR_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS) $(MIR_CORE_OBJECTS) $(TEST_MIR_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# Native callable occurrence mutation and structural ABI witnesses. The
# mutation probe includes its exact semantic owner to inspect sealed rows;
# omit only that duplicate owner from the official MIR link closure.
ifeq ($(LLVM_ENABLED),1)
CALLABLE_NATIVE_UNIT_STEMS = callable_occurrence_mutation_witness declarator_unit llvm_declarator_unit
ALL_DEP_FILES += $(addprefix $(BUILD_DIR)/tests/callable/,$(addsuffix .d,$(CALLABLE_NATIVE_UNIT_STEMS)))

$(BUILD_DIR)/tests/callable/%.o: tests/compiler/callable_native_authority/%.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@

$(BIN_DIR)/callable_occurrence_mutation_witness$(EXEEXT): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(filter-out $(BUILD_DIR)/semantic/callable_occurrence_receipt.o,$(SEMANTIC_OBJECTS)) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS) $(MIR_CORE_OBJECTS) $(BUILD_DIR)/tests/callable/callable_occurrence_mutation_witness.o | $(BIN_DIR)
	$(call pgy_link,$(THREAD_LINK_LIB))

$(BIN_DIR)/callable_c_declarator_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/callable/declarator_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

$(BIN_DIR)/callable_llvm_declarator_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/callable/llvm_declarator_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: callable-native-authority-test-smoke
callable-native-authority-test-smoke: $(PGY) $(BIN_DIR)/callable_occurrence_mutation_witness$(EXEEXT) $(BIN_DIR)/callable_c_declarator_unit$(EXEEXT) $(BIN_DIR)/callable_llvm_declarator_unit$(EXEEXT)
	python3 tests/compiler/callable_native_authority/callable_native_authority_gate.py --compiler "$(abspath $(PGY))" --mutation "$(abspath $(BIN_DIR)/callable_occurrence_mutation_witness$(EXEEXT))" --c-unit "$(abspath $(BIN_DIR)/callable_c_declarator_unit$(EXEEXT))" --llvm-unit "$(abspath $(BIN_DIR)/callable_llvm_declarator_unit$(EXEEXT))" --output-parent .tmp
else
.PHONY: callable-native-authority-test-smoke
callable-native-authority-test-smoke:
	@echo "callable-native-authority-test-smoke requires LLVM_ENABLED=1 for exact dual-backend checks" >&2
	@exit 1
endif

# HIR lowering test
$(HIR_TEST): $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(HIR_CORE_OBJECTS) $(TEST_HIR_OBJ) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# LSP server: one shared native object closure for executable and owner probe.
LSP_LINK_OBJECTS = $(COMMON_OBJECTS) $(LEXER_OBJECTS) $(PARSER_OBJECTS) $(SEMANTIC_OBJECTS) $(SEMANTIC_LINK_SUPPORT) $(DIR_CORE_OBJECTS) $(HIR_CORE_OBJECTS) $(RIR_CORE_OBJECTS) $(MIR_CORE_OBJECTS) $(AIR_CORE_OBJECTS) $(BUILD_DIR)/compiler/compiler_process.o $(LSP_OBJECTS)
$(PGY_LSP): $(LSP_LINK_OBJECTS) | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB))

# Required Linux GNU-linker fault probe. Other platforms retain the existing
# diagnostic and tooling conformance tests; no optional pass/skip in this gate.
LSP_AIR_AUTHORITY_WRAP_FLAGS := -Wl,--wrap=rir_lower,--wrap=rir_enrich_with_hir_flow,--wrap=air_synthesize
$(BUILD_DIR)/tests/lsp_air_authority_probe.o: tests/registry/lsp_air_authority_probe.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@

$(BIN_DIR)/lsp_air_authority_probe$(EXEEXT): $(filter-out $(BUILD_DIR)/lsp/pgy_lsp.o,$(LSP_LINK_OBJECTS)) $(BUILD_DIR)/tests/lsp_air_authority_probe.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(THREAD_LINK_LIB) $(LSP_AIR_AUTHORITY_WRAP_FLAGS))

.PHONY: lsp-air-canonical-authority-test-smoke
lsp-air-canonical-authority-test-smoke: $(BIN_DIR)/lsp_air_authority_probe$(EXEEXT)
	python3 tests/registry/lsp_air_authority_probe.py "$(abspath $(BIN_DIR)/lsp_air_authority_probe$(EXEEXT))"

ifneq ($(abspath $(PGY_LSP)),$(abspath $(REPO_BIN_DIR)/pgy-lsp$(EXEEXT)))
$(REPO_BIN_DIR)/pgy-lsp$(EXEEXT): $(PGY_LSP) | $(REPO_BIN_DIR)
	@cp -f "$<" "$@"
endif

# -----------------------------------------------------------------
# Compilation rules
# -----------------------------------------------------------------

# C sources
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c $(CONFIG_STAMP) | $(BUILD_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -c -o $@ $<
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

# Assembly sources
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.s | $(BUILD_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(NASM) $(ASMFLAGS) -o $@ $<

# -----------------------------------------------------------------
# Directory creation
# -----------------------------------------------------------------
$(BUILD_DIR):
	$(call pgy_mkdir_p,$(BUILD_DIR) \
		$(BUILD_DIR)/common \
		$(BUILD_DIR)/lexer \
		$(BUILD_DIR)/parser \
		$(BUILD_DIR)/semantic \
		$(BUILD_DIR)/codegen \
		$(BUILD_DIR)/compiler \
		$(BUILD_DIR)/runtime \
		$(BUILD_DIR)/runtime/async \
		$(BUILD_DIR)/lsp)
	$(call pgy_touch_ref,Makefile,$(BUILD_DIR))

$(CONFIG_STAMP): | $(BUILD_DIR)
	rm -f $(BUILD_DIR)/.config_llvm_*.stamp
	$(pgy_clean_build_artifacts)
	printf "LLVM_ENABLED=%s\nCC=%s\nCC_MACHINE=%s\n" \
		"$(LLVM_ENABLED)" "$(CC)" "$(CC_MACHINE)" > $@

$(BIN_DIR):
	$(call pgy_mkdir_p,$(BIN_DIR))
	$(call pgy_touch_ref,Makefile,$(BIN_DIR))

# Make names targets by their text, so the default relative BIN_DIR and the
# absolute REPO_BIN_DIR are two targets for one directory, and the absolute
# one needs its own rule on a tree that has no bin/ yet.
ifneq ($(BIN_DIR),$(REPO_BIN_DIR))
$(REPO_BIN_DIR):
	$(call pgy_mkdir_p,$(REPO_BIN_DIR))
endif

# -----------------------------------------------------------------
# Test execution targets
# -----------------------------------------------------------------
test: $(LEXER_TEST)
	@echo "=== Lexer Test ==="
	$(call pgy_run_native,$(LEXER_TEST))

test-parser: $(PARSER_TEST)
	@echo "=== Parser Test ==="
	$(call pgy_run_native,$(PARSER_TEST))

test-datastructures: $(DATASTRUCTURES_TEST)
	@echo "=== Data Structures Test ==="
	$(call pgy_run_native,$(DATASTRUCTURES_TEST))

test-security: $(SECURITY_TEST)
	@echo "=== Security Test ==="
	$(call pgy_run_native,$(SECURITY_TEST))

test-semantic: $(SEMANTIC_TEST) operator-overload-rules-test
	@echo "=== Semantic Analyzer Test ==="
	PGY_SEMPERF_VERIFY_CLASSIFY_MEMO=1 $(call pgy_run_native,$(SEMANTIC_TEST))

# Test-only native registry/context object substitutions. Follow the
# ownership_landing_allocation_unit architecture, without production switches.
OPTION_ALLOC_REPLACED_OBJECTS = $(BUILD_DIR)/codegen/c/transpiler_context.o $(BUILD_DIR)/codegen/c/transpiler_specialization_registry.o

$(BUILD_DIR)/tests/native_option_registry_context.o: $(SRC_DIR)/codegen/c/transpiler_context.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -Dmalloc=pgy_option_test_malloc -Drealloc=pgy_option_test_realloc -Dfree=pgy_option_test_free -c $< -o $@

$(BUILD_DIR)/tests/native_option_specialization_allocation_unit.o: tests/backend/native_option_specialization_allocation_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BIN_DIR)/native_option_specialization_allocation_unit$(EXEEXT): $(filter-out $(OPTION_ALLOC_REPLACED_OBJECTS),$(FRONTEND_OBJECTS)) $(BUILD_DIR)/tests/native_option_registry_context.o $(BUILD_DIR)/tests/native_option_specialization_allocation_unit.o | $(BIN_DIR)
	@$(call pgy_mkdir_p,$(dir $@))
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

.PHONY: native-option-specialization-allocation-test
native-option-specialization-allocation-test: $(BIN_DIR)/native_option_specialization_allocation_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/native_option_specialization_allocation_unit$(EXEEXT))

test-transpile: $(TRANSPILE_TEST) native-option-specialization-allocation-test
	@echo "=== C Backend Test ==="
	@$(call pgy_mkdir_p,$(abspath $(BUILD_DIR)/tmp))
	PGY_TEST_TMPDIR="$(abspath $(BUILD_DIR)/tmp)" $(call pgy_run_native,$(TRANSPILE_TEST))

generic-method-specialization-test-smoke: $(PGY) $(TRANSPILE_TEST)
	@$(call pgy_mkdir_p,$(abspath $(BUILD_DIR)/tmp))
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TRANSPILE_TEST_BIN="$(abspath $(TRANSPILE_TEST))" \
		"$(BASH)" tests/language/generic_method_specialization_smoke.sh

.PHONY: generic-method-specialization-test-smoke

test-memory: $(MEMORY_TEST)
	@echo "=== Memory Layout Test ==="
	$(call pgy_run_native,$(MEMORY_TEST))

test-lifecycle:
	@echo "=== Domain-Lifecycle Engine Unit Test ==="
	$(CC) -std=c11 -Wall -Wextra \
	    $(SEMANTIC_DIR)/lifecycle_state.c \
	    $(SEMANTIC_DIR)/test_lifecycle_state.c \
	    -o $(BUILD_DIR)/test_lifecycle$(EXEEXT)
	$(call pgy_run_native,$(BUILD_DIR)/test_lifecycle$(EXEEXT))

# Secure-slot scope safety regression (double-release, leak, capacity growth).
test-slot-scope: $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS)
	@echo "=== Secure Slot Scope Safety Test ==="
	$(CC) $(PLATFORM_CFLAGS) -std=c11 -Wall -I$(SRC_DIR) -I$(RUNTIME_DIR) \
	    $(RUNTIME_DIR)/test_slot_scope_safety.c \
	    $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS) \
	    -o $(BUILD_DIR)/test_slot_scope$(EXEEXT) \
	    $(if $(filter .exe,$(EXEEXT)),$(THREAD_LINK_LIB) -lbcrypt -ladvapi32 -liphlpapi,$(THREAD_LINK_LIB) -lssl -lcrypto)
	$(call pgy_run_native,$(BUILD_DIR)/test_slot_scope$(EXEEXT))

# Content capability gate regression (manifest grant + fail-closed denial).
test-capability: $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS)
	@echo "=== Capability Gate Test ==="
	$(CC) $(PLATFORM_CFLAGS) -std=c11 -Wall -I$(SRC_DIR) -I$(RUNTIME_DIR) \
	    $(RUNTIME_DIR)/test_capability_gate.c \
	    $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS) \
	    -o $(BUILD_DIR)/test_capability$(EXEEXT) \
	    $(if $(filter .exe,$(EXEEXT)),$(THREAD_LINK_LIB) -lbcrypt -ladvapi32 -liphlpapi,$(THREAD_LINK_LIB) -lssl -lcrypto)
	$(call pgy_run_native,$(BUILD_DIR)/test_capability$(EXEEXT))
	$(call pgy_run_native,$(BUILD_DIR)/test_capability$(EXEEXT) intersect)

# Resource budget gate (the quantitative sandbox axis): a per-kind budget the
# loader imposes; metered ops charge their kind and panic fail-closed on overrun.
test-budget: $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS)
	@echo "=== Resource Budget Gate Test ==="
	$(CC) $(PLATFORM_CFLAGS) -std=c11 -Wall -I$(SRC_DIR) -I$(RUNTIME_DIR) \
	    $(RUNTIME_DIR)/test_budget_gate.c \
	    $(RUNTIME_OBJECTS) $(RUNTIME_ASM_OBJECTS) \
	    -o $(BUILD_DIR)/test_budget$(EXEEXT) \
	    $(if $(filter .exe,$(EXEEXT)),$(THREAD_LINK_LIB) -lbcrypt -ladvapi32 -liphlpapi,$(THREAD_LINK_LIB) -lssl -lcrypto)
	$(call pgy_run_native,$(BUILD_DIR)/test_budget$(EXEEXT))

# Static capability manifest gate (items 1 + 2): the program's used-capability
# set is computed and emitted (--capability-manifest), and any function that
# uses a capability whose effect family it did not declare fails the gate.
builtin-capability-registry-test-smoke:
	"$(BASH)" tests/registry/builtin_capability_registry_smoke.sh

.PHONY: builtin-effect-registry-test-smoke
builtin-effect-registry-test-smoke:
	"$(BASH)" tests/registry/builtin_effect_registry_smoke.sh

test-capability-manifest: builtin-capability-registry-test-smoke builtin-effect-registry-test-smoke $(PGY)
	@echo "=== Capability Manifest Gate ==="
	PGY_BIN="$(abspath $(PGY))" $(BASH) tests/capability/run_manifest.sh

# Runtime sandbox-enforcement gate (the dynamic half): the host imposes a gate
# out-of-band (PGY_CAP_GRANT / PGY_BUDGET_ALLOC_BYTES) and the program fail-closes
# at run time IDENTICALLY on the C and LLVM backends. Regression guard for the
# single-instance gate-state fix (multi-instance g_pgy_budget/g_pgy_cap_granted
# silently disabled the LLVM gate until unified). LLVM cases self-skip if the
# backend cannot launch, so the C path is always covered.
test-capability-runtime: $(PGY)
	@echo "=== Sandbox Runtime-Enforcement Gate (C/LLVM parity) ==="
	PGY_BIN="$(abspath $(PGY))" $(BASH) tests/capability/run_runtime_enforce.sh

# Machine-neutral falsification gate (docs/semantics/18 Acceptance Rule,
# first exercise). The capability-machine projection consumes AIR-only facts:
# effect inventory, per-op capability masks, slot identity, and authority
# contract requirements. Promoted into test-all 2026-07-04 (WO-A1) after a
# 5-run byte-identical determinism check. Fail-closed either way: a compiler
# that cannot launch or emit AIR JSON turns the checklist RED (no silent
# skip), and the python-absent fallback is the shell gate, which hard-fails
# on any missing field or binary.
machine-neutral-status: $(PGY)
	@echo "=== Machine-Neutral Projection Status (AIR-only fact projection) ==="
	@{ command -v python3 >/dev/null 2>&1 && py=python3 || py=python; } ; \
	if command -v "$$py" >/dev/null 2>&1; then \
		"$$py" tests/machine_neutral/capability_projection_gate.py --pgy "$(abspath $(PGY))"; \
	else \
		PGY_BIN="$(abspath $(PGY))" $(BASH) tests/machine_neutral/capability_projection_shell_gate.sh; \
	fi

# AIR erasure dashboard gate (docs/semantics/14, WO-A2). Re-measures every
# fixture (AIR-declared A/B/C joined with gcc -O2 + nm physical residue) and
# enforces: substrate-floor pin (named symbols -- floor growth is RED until a
# human commits an attributed baseline), provable-fixture erasure (zero axis
# calls, nothing beyond the floor), bucket-C monotone non-increase, and
# no-new-drift. Windows-only instrumentation (powershell + mingw nm); wired
# into ci-windows' runnable block.
air-erasure-gate: $(PGY)
	@echo "=== AIR Erasure Dashboard Gate (declared A/B/C vs physical residue) ==="
	PGY_BIN="$(abspath $(PGY))" powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/air_erasure/measure.ps1
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/air_erasure/gate.ps1

# Codebase border registry (docs/154, B-0/B-1): pure-text include-edge checks
# locking the 8 compartment faces (backend twins, parser->semantic sanctioned
# faces, runtime upstream-zero, codegen->AIR zero). No compiler needed.
border-registry-test-smoke:
	@echo "=== Border Registry Include-Edge Smoke (docs/154) ==="
	$(BASH) tests/registry/border_registry_smoke.sh

# Source-level SoT guard: the budget charge for a metered kind must appear in
# BOTH the C-inline and LLVM-export twin of each allocation path, or the backends
# diverge in enforcement (the silent C/LLVM gap class). Pure textual -- no
# compiler -- so it is always load-bearing, even where the runtime fixtures skip.
test-budget-twin-parity:
	@echo "=== Budget-Charge Twin Parity (source SoT) ==="
	$(BASH) tests/capability/run_budget_twin_parity.sh

# Capability grant-policy twin parity (docs/190 A4): both the C-inline and
# LLVM-object twins must compute env INTERSECT manifest, or the two backends
# diverge on capability decisions. Pure textual -- always load-bearing.
test-cap-env-manifest-parity:
	@echo "=== Capability env-INTERSECT-manifest Twin Parity (source SoT) ==="
	$(BASH) tests/capability/run_cap_env_manifest_parity.sh

# Channel runtime twin op-set SoT guard (target #4 dual-backend unification):
# every op the C-inline channel twin exposes must have a matching LLVM export, or
# a program using that op compiles on C but diverges/fails on LLVM. Catches
# op-set drift the behavioral compare_backends fixtures cannot reach. Pure
# textual -- always load-bearing.
test-channel-twin-parity:
	@echo "=== Channel Twin Op-Set Parity (source SoT) ==="
	$(BASH) tests/capability/run_channel_twin_op_parity.sh

# Single entry point for the whole content-sandbox gate family (capability +
# resource budget, the qualitative + quantitative sandbox axes, external
# red-team R6). Runs the C unit gates, the source-level twin-parity SoT guards,
# and both the static (declared>=used) and dynamic (runtime fail-close, C/LLVM
# parity) enforcement gates. Wire this into CI to keep the sandbox enforcement
# continuously protected.
test-sandbox-gates: test-capability test-budget test-budget-twin-parity test-cap-env-manifest-parity test-channel-twin-parity test-capability-manifest test-capability-runtime runtime-spawn-context-propagation-test-smoke
	@echo "=== Sandbox gate family (capability + budget) PASS ==="

test-abi: $(ABI_TEST) $(PGY)
	@echo "=== ABI Spec Validation ==="
	$(call pgy_run_native,$(ABI_TEST))
	@echo "=== ABI Pipeline Smoke ==="
	PGY_BIN="$(abspath $(PGY))" \
	PGY_ABI_PIPELINE_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	$(BASH) tests/ir/abi_pipeline_smoke.sh

$(ABI_PERF_RUNTIME_RELEASE_OBS0): $(RUNTIME_DIR)/pgy_runtime_lib.c $(RUNTIME_DIR)/pgy_runtime.h
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) -O3 -DPGY_LLVM_ENABLED -DPGY_INTENT_OBSERVABILITY_ENABLED=0 -c -o $@ $<

$(ABI_PERF_RUNTIME_RELEASE_OBS1): $(RUNTIME_DIR)/pgy_runtime_lib.c $(RUNTIME_DIR)/pgy_runtime.h
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) -O3 -DPGY_LLVM_ENABLED -DPGY_INTENT_OBSERVABILITY_ENABLED=1 -c -o $@ $<

abi-perf-runtime: $(ABI_PERF_RUNTIME_RELEASE_OBS0) $(ABI_PERF_RUNTIME_RELEASE_OBS1)

test-abi-perf: $(ABI_PIPELINE_TEST) abi-perf-runtime
	@echo "=== ABI Pipeline Benchmark ==="
	$(if $(ABI_PERF_LINKER_ENV),$(ABI_PERF_LINKER_ENV) )PGY_PREBUILT_RUNTIME_OBJ_RELEASE_OBS0="$(ABI_PERF_RUNTIME_RELEASE_OBS0)" \
	PGY_PREBUILT_RUNTIME_OBJ_RELEASE_OBS1="$(ABI_PERF_RUNTIME_RELEASE_OBS1)" \
	PGY_ABI_PERF_MODE=1 $(call pgy_run_native,"$(ABI_PIPELINE_TEST)")

perf-summary:
	@test -n "$(PERF_LOG)" || { echo "usage: make perf-summary PERF_LOG=/path/to/test-abi-perf.log" >&2; exit 1; }
	$(BASH) tests/perf/perf_summary.sh "$(PERF_LOG)"

perf-contract-test-smoke:
	"$(BASH)" tests/perf/perf_contract_smoke.sh

backend-fail-closed-test-smoke: parallel-capture-projection-test-smoke
	"$(BASH)" tests/backend/backend_fail_closed_smoke.sh

native-match-scrutinee-single-evaluation-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_NATIVE_BOUNDARY_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/backend/native_match_scrutinee_single_evaluation_smoke.sh

native-c-callable-macro-hygiene-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	"$(BASH)" tests/backend/native_c_callable_macro_hygiene_smoke.sh

# An Array mutator on a nested member writes back to the member's storage
# through native C's ordered-call lowering and LLVM, and a temporary receiver
# is refused. call-argument-evaluation-order-test-smoke runs it in CI.
.PHONY: array-member-mutation-test-smoke
array-member-mutation-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/array_member_mutation_smoke.sh

native-imported-private-nominal-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_NATIVE_BOUNDARY_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/backend/native_imported_private_nominal_smoke.sh

native-nominal-layout-order-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_NATIVE_BOUNDARY_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/backend/native_nominal_layout_order_smoke.sh

native-string-result-control-ownership-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/string_result_control_ownership_smoke.sh

native-loop-local-collection-cleanup-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/loop_local_collection_cleanup_smoke.sh

native-empty-collection-rebind-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/empty_collection_rebind_smoke.sh

native-owned-collection-rebind-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/owned_collection_rebind_smoke.sh

native-call-result-rebind-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/call_result_rebind_smoke.sh

native-container-shared-storage-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	"$(BASH)" tests/ownership/container_shared_storage_smoke.sh

native-compiler-boundary-regression-test-smoke: \
	operator-overload-rules-test-smoke \
	native-match-scrutinee-single-evaluation-test-smoke \
	native-c-callable-macro-hygiene-test-smoke \
	native-imported-private-nominal-test-smoke \
	native-nominal-layout-order-test-smoke \
	native-string-result-control-ownership-test-smoke

.PHONY: native-match-scrutinee-single-evaluation-test-smoke \
	native-loop-local-collection-cleanup-test-smoke \
	native-empty-collection-rebind-test-smoke \
	native-owned-collection-rebind-test-smoke \
	native-call-result-rebind-test-smoke \
	native-container-shared-storage-test-smoke \
	native-c-callable-macro-hygiene-test-smoke \
	native-imported-private-nominal-test-smoke \
	native-nominal-layout-order-test-smoke \
	native-string-result-control-ownership-test-smoke \
	native-compiler-boundary-regression-test-smoke

parallel-capture-projection-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_capture_projection_smoke.sh

domain-runtime-topology-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_DOMAIN_RUNTIME_TOPOLOGY_BACKENDS="$${PGY_DOMAIN_RUNTIME_TOPOLOGY_BACKENDS:-$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)}" \
	"$(BASH)" tests/ir/domain_runtime_topology_smoke.sh

.PHONY: domain-runtime-topology-test-smoke parallel-capture-projection-test-smoke

worker-boundary-ub-test-smoke:
	"$(BASH)" tests/parallel/worker_boundary_ub_smoke.sh

perf-c-baseline-test-smoke: $(PGY)
	PGY_BIN="$(PGY)" CC="$(CC)" "$(BASH)" tests/perf/perf_c_baseline_smoke.sh

pergyra-mul-coq-benchmark-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/proof/pergyra_mul_coq_benchmark.sh

.PHONY: pergyra-mul-coq-benchmark-test-smoke

evidence-guard-amortization-test-smoke: $(PGY)
	PGY_BIN="$(PGY)" CC="$(CC)" "$(BASH)" tests/ir/evidence_guard_amortization_smoke.sh

# ============================================================
# Compile-Speed Timing Baseline (docs/126 §7)
#
# Walks the regression suite and records per-phase wall-clock
# into review/timing_baseline_YYYYMMDD.log so future PRs can
# diff against a baseline. Not for release-time perf claims;
# this is engineering-discipline measurement only.
# ============================================================
timing: $(PGY)
	@echo "=== Compile-speed timing baseline (docs/126 §7) ==="
	@mkdir -p review
	@TIMING_LOG="review/timing_baseline_$$(date +%Y%m%d).log"; \
	echo "# Pergyra compile-speed timing baseline" > $$TIMING_LOG; \
	echo "# date: $$(date -Iseconds)" >> $$TIMING_LOG; \
	echo "# cc:   $$($(CC) --version | head -n1)" >> $$TIMING_LOG; \
	echo "# host: $$(uname -srm)" >> $$TIMING_LOG; \
	echo "" >> $$TIMING_LOG; \
	for ex in examples/basic.pgy examples/battle_sim.pgy examples/async_demo.pgy; do \
	  if [ -f "$$ex" ]; then \
	    echo "## $$ex" >> $$TIMING_LOG; \
	    /usr/bin/time -f "wall_seconds=%e user_seconds=%U sys_seconds=%S max_rss_kb=%M" \
	      $(PGY) "$$ex" --emit-llvm -o /tmp/pgy_timing_out 2>>$$TIMING_LOG || \
	      $(PGY) "$$ex" --emit-llvm -o /tmp/pgy_timing_out 2>&1 | head -n3 >> $$TIMING_LOG; \
	    echo "" >> $$TIMING_LOG; \
	  fi; \
	done; \
	echo "[timing] baseline written to $$TIMING_LOG"

test-concurrency: $(CONCURRENCY_TEST)
	@echo "=== Concurrency Test ==="
	$(call pgy_run_native,$(CONCURRENCY_TEST))

test-dir: $(DIR_TEST)
	@echo "=== DIR Test ==="
	$(call pgy_run_native,$(DIR_TEST))

test-air: $(AIR_TEST)
	@echo "=== AIR Test ==="
	$(call pgy_run_native,$(AIR_TEST))

test-rir: $(RIR_TEST)
	@echo "=== RIR Test ==="
	$(call pgy_run_native,$(RIR_TEST))

test-mir: $(MIR_TEST) $(PGY)
	@echo "=== MIR Test ==="
	$(call pgy_run_native,$(MIR_TEST))
	$(MAKE) native-loop-local-collection-cleanup-test-smoke
	$(MAKE) native-empty-collection-rebind-test-smoke
	$(MAKE) native-owned-collection-rebind-test-smoke
	$(MAKE) native-call-result-rebind-test-smoke
	$(MAKE) native-container-shared-storage-test-smoke
	PGY_BIN="$(abspath $(PGY))" \
	PGY_DOMAIN_RUNTIME_TOPOLOGY_BACKENDS="$${PGY_DOMAIN_RUNTIME_TOPOLOGY_BACKENDS:-$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)}" \
	"$(BASH)" tests/ir/domain_runtime_topology_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/destructure_type_fact_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/match_binding_type_fact_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_stmt_render_fail_closed_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/mir_speculation_fact_smoke.sh

test-hir: $(HIR_TEST) collection-owned-local-transition-test
	@echo "=== HIR Test ==="
	$(call pgy_run_native,$(HIR_TEST))

windows-build-smoke: all-with-tests
	@echo "=== Windows Build Smoke ==="
	@echo "built compiler/LSP and explicit frontend/runtime test binaries with CC=$(CC)"

test-all:
	$(MAKE) test
	$(MAKE) test-parser
	$(MAKE) test-datastructures
	$(MAKE) test-semantic
	$(MAKE) test-transpile
	$(MAKE) test-memory
	$(MAKE) test-abi
	$(MAKE) test-concurrency
	$(MAKE) test-dir
	$(MAKE) test-air
	$(MAKE) machine-neutral-status
	$(MAKE) test-rir
	$(MAKE) rir-parameter-text-lifetime-test
	$(MAKE) test-mir
	$(MAKE) test-hir
	$(MAKE) native-compiler-boundary-regression-test-smoke
	$(MAKE) ast-destroy-coverage-test-smoke
	$(MAKE) c-backend-tmpfile-test-smoke
	@echo "=== All Frontend Tests Completed ==="

# WO-SEC-2: the memory-safety question -- are there leaks, use-after-frees,
# or UB in here? -- had no answer, and an unanswered safety question is not
# a passing grade, it is an unmeasured one. This runs the batteries we
# already have under ASan+UBSan so the answer is evidence.
#
# Sanitized objects go to their own BUILD_DIR/BIN_DIR: make cannot tell them
# apart from release objects, and a mixed link produces a binary that runs
# but does not detect. Toolchains without libasan (MinGW) cannot run this;
# use Linux/WSL or a clang that ships the runtime.
# Scoped by target triple: a sanitizer tree built by MinGW and one built by
# Linux gcc must not share a directory. They did, once -- the leftover .d
# files carried Windows drive-letter paths, and make read the colon as a
# second target and died with "multiple target patterns" instead of saying
# the tree was from another toolchain.
ASAN_BUILD_DIR ?= build-asan-$(CC_MACHINE)
ASAN_BIN_DIR   ?= bin-asan-$(CC_MACHINE)
ASAN_PGY       ?= $(ASAN_BIN_DIR)/pgy$(EXEEXT)
# Batteries re-run under the sanitizers for MEMORY faults, not for pass/fail --
# they already pass. They earn their place by driving many analyses in one
# process, which is the only way to see a Type freed by analysis N and read by
# analysis N+1. A single compile cannot: it never gets to N+1. That is exactly
# the use-after-free the singleton registry bug produced, and the shape pgy-lsp
# runs in. test_mir also crosses the DIR destruction boundary before validating
# and serializing MIR, so borrowed cross-stage identity strings are observable.
ASAN_UNIT_BATTERIES ?= test_air test_semantic test_parser test_mir ownership_landing_allocation_unit native_option_specialization_allocation_unit
ASAN_UNIT_BINARIES  := $(addprefix $(ASAN_BIN_DIR)/,$(addsuffix $(EXEEXT),$(ASAN_UNIT_BATTERIES)))

# TSan is a separate instrumentation lane. It cannot be combined with ASan,
# and its question is narrower: do the exercised pool/channel/cancellation
# state transitions contain a data race?
TSAN_BUILD_DIR ?= build-tsan-$(CC_MACHINE)
TSAN_BIN_DIR   ?= bin-tsan-$(CC_MACHINE)
TSAN_CONCURRENCY_TEST ?= $(TSAN_BIN_DIR)/test_concurrency$(EXEEXT)

ast-destroy-coverage-test-smoke:
	"$(BASH)" tests/repo/ast_destroy_coverage_smoke.sh

c-backend-tmpfile-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/c_backend_tmpfile_smoke.sh

# Two axes, because one sanitizer run cannot ask both questions honestly:
#   - the compiler over a real corpus, leak detection ON: does compiling leak?
#   - the unit batteries, leak detection OFF: does anything use freed memory or
#     execute UB? (Leaks there are harness untidiness -- several tests never
#     destroy the ASTs they build -- and are not a property of the compiler.)
# LLVM_ENABLED=0: the LLVM leg needs llvm-c headers the sanitizer host may not
# have. The frontend and the C backend, where the allocations live, are covered.
asan-uaf-witness-test-smoke:
	CC="$(CC)" "$(BASH)" tests/ownership/asan_uaf_witness_smoke.sh

mir-parallel-capture-allocation-test-smoke:
	CC="$(CC)" "$(BASH)" tests/parallel/mir_parallel_capture_allocation_smoke.sh

test-asan: asan-uaf-witness-test-smoke mir-parallel-capture-allocation-test-smoke
	@echo "=== Sanitizer gate: ASan + UBSan ($(PGY_SANITIZERS)) ==="
	$(MAKE) SANITIZE=1 \
	        LLVM_ENABLED=0 \
	        BUILD_DIR=$(ASAN_BUILD_DIR) \
	        BIN_DIR=$(ASAN_BIN_DIR) \
	        PGY_DEBUG_SYMBOLS=1 \
	        $(ASAN_PGY) $(ASAN_UNIT_BINARIES) $(ASAN_BIN_DIR)/rir_parameter_text_lifetime_unit$(EXEEXT)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 LSAN_OPTIONS=exitcode=87:use_stacks=0:use_registers=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$(ASAN_BIN_DIR)/rir_parameter_text_lifetime_unit$(EXEEXT)"
	PGY_ASAN_BIN="$(abspath $(ASAN_PGY))" "$(BASH)" tests/backend/sanitizer_compile_smoke.sh
	@echo "--- batteries under the sanitizers (use-after-free / UB) ---"
	@for battery in $(ASAN_UNIT_BINARIES); do \
	    echo "  $$battery"; \
	    ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 \
	    UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
	    "$$battery" > .tmp/asan-$$(basename $$battery).log 2>&1 \
	        || { echo "  FAULT in $$battery -- see .tmp/asan-$$(basename $$battery).log" >&2; \
	             grep -n -m 3 -C 20 -E 'ERROR: AddressSanitizer|SUMMARY: AddressSanitizer|runtime error:|FAIL|=== Results:' \
	                 .tmp/asan-$$(basename $$battery).log >&2 \
	                 || tail -80 .tmp/asan-$$(basename $$battery).log >&2; \
	             exit 1; }; \
	done
	@echo "=== Sanitizer gate: clean ==="

# The other half of the sanitizer question. test-asan asks whether the COMPILER
# commits UB while compiling; this asks whether the code it EMITS commits UB
# when it runs -- a surface backend_compare cannot see, because comparing the C
# lowering against the LLVM lowering passes UB that is present in both. Uses the
# ordinary $(PGY): the program under the sanitizer is the emitted one, not pgy.
emitted-c-sanitizer-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_SAN_CC="$(CC)" \
	    "$(BASH)" tests/backend/emitted_c_sanitizer_smoke.sh

tsan-race-witness-test-smoke:
	CC="$(CC)" "$(BASH)" tests/parallel/tsan_race_witness_smoke.sh

test-tsan: tsan-race-witness-test-smoke
	@echo "=== Sanitizer gate: TSan (thread) ==="
	$(MAKE) SANITIZE=1 \
	        PGY_SANITIZERS=thread \
	        LLVM_ENABLED=0 \
	        BUILD_DIR=$(TSAN_BUILD_DIR) \
	        BIN_DIR=$(TSAN_BIN_DIR) \
	        PGY_DEBUG_SYMBOLS=1 \
	        $(TSAN_CONCURRENCY_TEST)
	PGY_TSAN_CONCURRENCY_BIN="$(abspath $(TSAN_CONCURRENCY_TEST))" \
		"$(BASH)" tests/parallel/tsan_concurrency_smoke.sh
	@echo "=== Sanitizer gate: TSan clean ==="

llvm-test:
	$(MAKE) LLVM_ENABLED=1 test

llvm-test-parser:
	$(MAKE) LLVM_ENABLED=1 test-parser

llvm-test-semantic:
	$(MAKE) LLVM_ENABLED=1 test-semantic

llvm-test-transpile:
	$(MAKE) LLVM_ENABLED=1 test-transpile

llvm-test-memory:
	$(MAKE) LLVM_ENABLED=1 test-memory

llvm-test-concurrency:
	$(MAKE) LLVM_ENABLED=1 test-concurrency

llvm-test-rir:
	$(MAKE) LLVM_ENABLED=1 test-rir

llvm-test-mir:
	$(MAKE) LLVM_ENABLED=1 test-mir

llvm-test-dir:
	$(MAKE) LLVM_ENABLED=1 test-dir

llvm-test-hir:
	$(MAKE) LLVM_ENABLED=1 test-hir

llvm-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/backend/llvm_smoke.sh

llvm-runtime-aggregate-return-abi-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/llvm_runtime_aggregate_return_abi_smoke.sh

llvm-test-abi-same-process: $(ABI_PIPELINE_TEST)
	@echo "=== ABI Pipeline Same-Process LLVM Regression ==="
	"$(BASH)" tests/ir/abi_pipeline_same_process_smoke.sh "$(ABI_PIPELINE_TEST)"

fmt-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/repo/fmt_smoke.sh

# pgy-lsp opens a live session through the installed self-host LSP sibling.
# CI builds into a BIN_DIR that holds only the driver artifact, so the
# sibling must be built and named here or the conformance probe dies with
# "self-host live session is unavailable".
tooling-conformance-test-smoke: $(PGY) $(PGY_LSP) self-host-compiler self-host-lsp
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
		PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		PGY_SELF_LSP_BIN="$(abspath $(SELF_HOST_LSP))" PGY_CC="$(CC)" \
		"$(BASH)" tests/repo/tooling_conformance_smoke.sh

stdlib-test-smoke:
	$(MAKE) $(PGY)
	PGY_STDLIB_BACKENDS="$${PGY_STDLIB_BACKENDS:-$(STDLIB_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/repo/stdlib_surface_smoke.sh
	PGY_HOST_TASK_SLOT_BACKENDS="$${PGY_HOST_TASK_SLOT_BACKENDS:-$(STDLIB_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/host_task_slot_smoke.sh
	PGY_HOST_TASK_POLICY_BACKENDS="$${PGY_HOST_TASK_POLICY_BACKENDS:-$(STDLIB_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/host_task_policy_smoke.sh

pgy-math-registry-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" \
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
	"$(BASH)" tests/registry/pgy_math_registry_admission_smoke.sh

pgy-math-adversarial-matrix-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" \
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
	PGY_MATH_ROOT="$${PGY_MATH_ROOT:?set PGY_MATH_ROOT to the PgyMath checkout}" \
	"$(BASH)" tests/registry/pgy_math_adversarial_matrix_smoke.sh

host-task-slot-test-smoke: $(PGY)
	PGY_HOST_TASK_SLOT_BACKENDS="$${PGY_HOST_TASK_SLOT_BACKENDS:-$(STDLIB_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/host_task_slot_smoke.sh

host-task-policy-test-smoke: $(PGY)
	PGY_HOST_TASK_POLICY_BACKENDS="$${PGY_HOST_TASK_POLICY_BACKENDS:-$(STDLIB_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/host_task_policy_smoke.sh

.PHONY: host-task-slot-test-smoke host-task-policy-test-smoke

stage4-determinism-test-smoke:
	$(MAKE) $(PGY)
	PGY_STAGE4_DETERMINISM_BACKENDS="$${PGY_STAGE4_DETERMINISM_BACKENDS:-$(STAGE4_DETERMINISM_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/stage4_determinism_smoke.sh

filesystem-directory-walk-test-smoke:
	$(MAKE) $(PGY)
	PGY_FILESYSTEM_WALK_BACKENDS="$${PGY_FILESYSTEM_WALK_BACKENDS:-$(FILESYSTEM_WALK_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/filesystem_directory_walk_smoke.sh

# Rooted typed write contract: reuse the native compiler from the same build.
.PHONY: runtime-typed-write-root-resolution-test-smoke runtime-typed-write-root-resolution-windows-test-smoke
runtime-typed-write-root-resolution-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" CC="$(CC)" "$(BASH)" tests/runtime/typed_write_root_resolution_contract_smoke.sh

runtime-typed-write-root-resolution-windows-test-smoke:
	$(MAKE) $(PGY)
	@mkdir -p .tmp; work="$$(mktemp -d .tmp/rooted-write-windows.XXXXXX)"; \
	python3 tests/runtime/typed_write_root_resolution_windows_smoke.py --pgy "$$(cygpath -w "$(abspath $(PGY))")" --cc "$(CC)" --nm nm --work "$$(cygpath -w "$$work/run")" --backend c --link-lib=-lwinpthread --link-lib=-lbcrypt --link-lib=-ladvapi32 --link-lib=-liphlpapi

module-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/language/module_smoke.sh

ir-pipeline-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/ir/ir_pipeline_probe.sh

cfg-body-dataflow-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/cfg_body_dataflow_smoke.sh

loop-flow-summary-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/loop_flow_summary_smoke.sh

iteration-type-fact-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/iteration_type_fact_smoke.sh

compatibility-evolution-native-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/compatibility_evolution_native_smoke.sh

function-param-flow-summary-test-smoke: readonly-map-query-fact-phase-test flow-rows-check-memo-test flow-closure-worklist-test default-aggregate-copy-graph-test
	$(MAKE) $(PGY)
	PGY_FUNCTION_PARAM_FLOW_BACKENDS="$${PGY_FUNCTION_PARAM_FLOW_BACKENDS:-$(FUNCTION_PARAM_FLOW_BACKENDS)}" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/function_param_flow_summary_smoke.sh
	PGY_FUNCTION_PARAM_FLOW_BACKENDS="$${PGY_FUNCTION_PARAM_FLOW_BACKENDS:-$(FUNCTION_PARAM_FLOW_BACKENDS)}" PGY_VERIFY_FLOW_CURRENCY_MEMO=1 PGY_VERIFY_FLOW_WORKLIST=1 PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/function_param_flow_summary_smoke.sh

.PHONY: readonly-map-query-test-smoke
readonly-map-query-test-smoke: $(PGY) $(BIN_DIR)/readonly_map_query_fact_phase_unit$(EXEEXT)
	PGY_BIN="$(abspath $(PGY))" READONLY_MAP_FACT_UNIT="$(abspath $(BIN_DIR)/readonly_map_query_fact_phase_unit$(EXEEXT))" "$(BASH)" tests/ownership/readonly_map_query_smoke.sh

hir-function-param-flow-summary-test-smoke: $(HIR_TEST)
	HIR_TEST_BIN="$(abspath $(HIR_TEST))" "$(BASH)" tests/ir/hir_function_param_flow_summary_smoke.sh

rir-function-param-flow-summary-test-smoke: $(RIR_TEST)
	"$(BASH)" tests/ir/rir_function_param_flow_summary_smoke.sh

rir-resource-flow-identity-test-smoke: $(RIR_TEST) $(PGY)
	RIR_TEST_BIN="$(abspath $(RIR_TEST))" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/rir_resource_flow_identity_smoke.sh

mir-function-param-flow-summary-test-smoke: $(MIR_TEST)
	"$(BASH)" tests/ir/mir_function_param_flow_summary_smoke.sh

air-function-param-flow-summary-test-smoke: $(AIR_TEST)
	AIR_TEST_BIN="$(abspath $(AIR_TEST))" "$(BASH)" tests/ir/air_function_param_flow_summary_smoke.sh

air-mir-binding-test-smoke: $(AIR_TEST) $(PGY)
	AIR_TEST_BIN="$(abspath $(AIR_TEST))" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/air_mir_binding_smoke.sh

# The MIR flow identity gates run one shared build of the MIR lowering tool
# per job (tests/self_hosted/mir_lower_tool_build_owner.sh). Each recipe
# names the launcher its gate uses; matching receipts keep the build.
MIR_LOWER_TOOL_DIR := $(abspath .tmp/self_hosted/mir_lower_tool)

self-host-mir-function-param-flow-summary-test-smoke:
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_function_param_flow_summary_smoke.sh

self-host-mir-resource-flow-identity-test-smoke:
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_resource_flow_identity_smoke.sh

self-host-mir-loop-flow-summary-test-smoke:
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_loop_flow_summary_identity_smoke.sh

self-host-mir-receiver-carriage-admission-test-smoke:
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_receiver_carriage_admission_owner.sh

# The MIR lowering tool is the job's shared build, and the DRV-2 driver is the
# installed one, as in the other DRV-2 owners above: compiling the DRV-2 entry
# from source again exceeds a 16 GB runner
# (docs/truth/evidence/2026-11-15_weekly_driver_shard_causes.md).
self-host-mir-machine-layer-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" PGY_BIN="$(abspath $(PGY))" \
		PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/mir_machine_layer_smoke.sh

.PHONY: self-host-mir-row-mutation-cost-test-smoke
self-host-mir-row-mutation-cost-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_row_mutation_cost_owner.sh

.PHONY: self-host-mir-row-borrow-retention-c-test-smoke self-host-mir-row-borrow-retention-llvm-test-smoke
self-host-mir-row-borrow-retention-c-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" timeout 300 "$(BASH)" tests/self_hosted/parity/mir/mir_row_borrow_retention_owner.sh c

self-host-mir-row-borrow-retention-llvm-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" timeout 300 "$(BASH)" tests/self_hosted/parity/mir/mir_row_borrow_retention_owner.sh llvm

mir-declaration-inventory-test-smoke:
	"$(BASH)" tests/ir/mir_declaration_inventory_smoke.sh

package-module-resolver-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/package_module_resolver_smoke.sh

unicode-policy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/repo/unicode_policy_smoke.sh

build-source-inventory-test-smoke:
	"$(BASH)" tests/repo/build_source_inventory_smoke.sh
	"$(BASH)" tests/perf/build_pressure_contract_smoke.sh

ci-step-runner-test-smoke:
	"$(BASH)" tests/repo/ci_step_runner_smoke.sh

__pgy_build_source_inventory_print:
	$(foreach src,$(BUILD_SOURCE_INVENTORY_SOURCES),$(info $(src)))
	$(foreach src,$(BUILD_CONTRACT_INVENTORY_FILES),$(info $(src)))
	@:

source-utf8-test-smoke:
	"$(BASH)" tests/repo/source_utf8_smoke.sh

observability-schema-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/observability_schema_smoke.sh

memory-concurrency-model-test-smoke: structured-spawn-lifecycle-test-smoke $(PGY)
	PGY_MEMORY_CONCURRENCY_BACKENDS="$${PGY_MEMORY_CONCURRENCY_BACKENDS:-$(MEMORY_CONCURRENCY_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/memory_concurrency_model_smoke.sh

structured-spawn-lifecycle-test-smoke: $(PGY)
	PGY_MEMORY_CONCURRENCY_BACKENDS="$${PGY_MEMORY_CONCURRENCY_BACKENDS:-$(MEMORY_CONCURRENCY_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/structured_spawn_lifecycle_smoke.sh

documentation-quality-test-smoke:
	"$(BASH)" tests/repo/documentation_quality_smoke.sh
	"$(BASH)" tests/registry/post_selfhost_validation_manifest_smoke.sh

post-selfhost-validation-manifest-test-smoke:
	"$(BASH)" tests/registry/post_selfhost_validation_manifest_smoke.sh

parallel-backpressure-stress-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_backpressure_stress_smoke.sh

channel-pool-starvation-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/channel_pool_starvation_probe.sh

nested-parallel-witness-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/nested_parallel_witness_smoke.sh

parallel-worker-invariance-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_worker_invariance_smoke.sh

parallel-budget-chunk-charge-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_budget_chunk_charge_smoke.sh

parallel-join-emit-shape-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_join_emit_shape_smoke.sh

selfhost-parallel-chunk-policy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/selfhost_parallel_chunk_policy_smoke.sh

selfhost-parallel-lane-policy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/selfhost_parallel_lane_policy_smoke.sh

# Verified spawn-lane plan bridge contract (producer refusals, per-site
# fail-closed lookup, driver-produces/backend-consumes). See
# spawn_lane_plan_owner.pgy.
selfhost-spawn-lane-plan-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/selfhost_spawn_lane_plan_smoke.sh

# Movable-lane M:N executor witness (docs/194 WO-MN-1): materialization in
# both linked-runtime objects, movable==pool invariance, cooperative cancel,
# and the inline-mode fail-closed backstop. Pure C harnesses; no pgy needed.
mn-executor-test-smoke:
	"$(BASH)" tests/parallel/mn_executor_smoke.sh

# docs/177 F1 / docs/188 R5: the two availability fallbacks (inactive pool,
# malformed PGY_WORKERS) must warn on stderr and stay silent on a live pool.
parallel-pool-inactive-witness-test-smoke:
	"$(BASH)" tests/parallel/parallel_pool_inactive_witness_smoke.sh

# PgyRegion chained-block allocator witness (WO-REG-1, docs/197): chained
# growth with stable pointers, address alignment, region-owned string concat,
# reset reuse, inline==extern materialization, and budget fail-closed. Pure C
# harnesses against the real runtime headers; no pgy needed.
region-arena-test-smoke:
	"$(BASH)" tests/ownership/region_arena_smoke.sh

string-clone-release-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" CC=clang "$(BASH)" tests/ownership/string_clone_release_smoke.sh

ALL_DEP_FILES += $(BUILD_DIR)/tests/string_clone_region_unit.d
$(BUILD_DIR)/tests/string_clone_region_unit.o: tests/compiler/string_clone_region_unit.c
	@$(call pgy_mkdir_p,$(dir $@))
	$(CC) $(CFLAGS) $(DEPFLAGS) -MF $(@:.o=.d) -I$(SRC_DIR) -c $< -o $@
	@-sed -i -E 's#[A-Za-z]:/$(notdir $(PROJECT_ROOT))/##g; s#([A-Za-z]):/#\1\\:/#g' $(@:.o=.d) 2>/dev/null || true

$(BIN_DIR)/string_clone_region_unit$(EXEEXT): $(FRONTEND_OBJECTS) $(BUILD_DIR)/tests/string_clone_region_unit.o | $(BIN_DIR)
	$(call pgy_link,$(LDFLAGS_LLVM) $(THREAD_LINK_LIB) -lm)

string-clone-region-unit-test: $(BIN_DIR)/string_clone_region_unit$(EXEEXT)
	$(call pgy_run_native,$(BIN_DIR)/string_clone_region_unit$(EXEEXT))

.PHONY: string-clone-region-unit-test
test-mir: string-clone-region-unit-test

region-backend-wiring-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/region_backend_wiring_smoke.sh

.PHONY: region-arena-test-smoke region-backend-wiring-test-smoke string-clone-release-test-smoke

# Verified region plan logic gate (WO-REG-1 REG-1b, docs/197): row build /
# lookup / dispose / conflict refusal / fail-closed AIR-certificate gate. Pure
# C; the driver now produces this immutable plan before backend dispatch.
REGION_PLAN_UNIT_BIN := $(BUILD_DIR)/region_plan_unit$(EXEEXT)

$(REGION_PLAN_UNIT_BIN): tests/ownership/region_plan_unit.c src/compiler/verified_region_plan.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -I src/compiler -I src -o $@ tests/ownership/region_plan_unit.c src/compiler/verified_region_plan.c

region-plan-unit-test-smoke: $(REGION_PLAN_UNIT_BIN)
	$(REGION_PLAN_UNIT_BIN)
.PHONY: region-plan-unit-test-smoke

# Region escape analysis v1 gate (WO-REG-1 REG-1c, docs/197): the sound
# certification rule (a string concat that is a DIRECT Print argument
# is region-safe, with its nested left-spine concats; everything else stays
# HEAP) and per-function scope-id allocation, against hand-built AST nodes.
# The semantic owner traverses the bounded AST shape after type checking and
# emits stable escape facts; this unit links that owner directly and keeps the
# missing-fact case fail-closed.
REGION_ESCAPE_UNIT_BIN := $(BUILD_DIR)/region_escape_unit$(EXEEXT)

REGION_ESCAPE_UNIT_SOURCES := tests/ownership/region_escape_unit.c \
    src/semantic/region_escape_fact.c src/semantic/region_retention_summary.c \
    src/common/numeric_parse.c src/parser/ast.c src/parser/ast_identity.c \
    src/parser/ast_identity_node.c src/parser/ast_identity_api.c \
    src/parser/ast_destroy.c src/parser/ast_destroy_domain.c \
    src/parser/ast_constructors.c src/parser/ast_decl_accessors.c \
    src/parser/ast_func_accessors.c src/parser/ast_block_match_event_accessors.c \
    src/parser/ast_expr_control_accessors.c src/parser/ast_expr_call_accessors.c \
    src/parser/ast_async_lambda_accessors.c

$(REGION_ESCAPE_UNIT_BIN): $(REGION_ESCAPE_UNIT_SOURCES) src/semantic/region_retention_summary.h src/semantic/builtin_argument_retention_registry.def | $(BUILD_DIR)
	$(CC) $(CFLAGS) -I src/compiler -I src -o $@ $(REGION_ESCAPE_UNIT_SOURCES)

region-escape-unit-test-smoke: $(REGION_ESCAPE_UNIT_BIN)
	$(REGION_ESCAPE_UNIT_BIN)
.PHONY: region-escape-unit-test-smoke

.PHONY: builtin-argument-retention-registry-test-smoke
builtin-argument-retention-registry-test-smoke: region-escape-unit-test-smoke
	"$(BASH)" tests/registry/builtin_argument_retention_registry_smoke.sh

# The call hand-off rule (src/semantic/call_handoff_rule.def): its rendered C
# header and source and Pergyra owner stay current, a malformed rule is
# refused, and the two renderings answer every decision cell alike.
.PHONY: call-handoff-rule-test-smoke
call-handoff-rule-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/registry/call_handoff_rule_smoke.sh

# "No mechanism without a consumer": censuses each declared mechanism against
# its actual consumers, both directions. See reachability_owner.pgy.
selfhost-reachability-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/selfhost_reachability_contract_smoke.sh

parallel-production-contract-test-smoke: \
		channel-pool-starvation-test-smoke \
		channel-timeout-wakeup-test-smoke \
		nested-parallel-witness-test-smoke \
		parallel-worker-invariance-test-smoke \
		parallel-budget-chunk-charge-test-smoke \
		parallel-join-emit-shape-test-smoke \
		selfhost-parallel-chunk-policy-test-smoke \
		selfhost-parallel-lane-policy-test-smoke \
		selfhost-spawn-lane-plan-test-smoke \
		mn-executor-test-smoke \
		parallel-pool-inactive-witness-test-smoke

.PHONY: string-value-copy-test-smoke
string-value-copy-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/string_value_copy_smoke.sh

.PHONY: channel-timeout-wakeup-test-smoke
channel-timeout-wakeup-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/channel_timeout_wakeup_smoke.sh

.PHONY: string-sort-runtime-test-smoke
string-sort-runtime-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/string_sort_runtime_smoke.sh

runtime-cache-identity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/runtime_cache_identity_smoke.sh

ARENA_LEDGER_BIN := $(BUILD_DIR)/arena_ledger_smoke$(EXEEXT)

$(ARENA_LEDGER_BIN): tests/ownership/arena_ledger_smoke.c $(BUILD_DIR)/common/arena.o
	$(CC) $(CFLAGS) -o $@ tests/ownership/arena_ledger_smoke.c $(BUILD_DIR)/common/arena.o

arena-ledger-test-smoke: $(ARENA_LEDGER_BIN)
	$(ARENA_LEDGER_BIN)

RUNTIME_CONTEXT_BIN := $(BUILD_DIR)/runtime_context_smoke$(EXEEXT)

$(RUNTIME_CONTEXT_BIN): tests/runtime/runtime_context_smoke.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ tests/runtime/runtime_context_smoke.c $(THREAD_LINK_LIB) -lm

runtime-context-test-smoke: $(RUNTIME_CONTEXT_BIN)
	$(RUNTIME_CONTEXT_BIN)

# Spawn-time runtime authority proof: the inline header, C extern runtime, and
# LLVM runtime materialization must all preserve capability masks, share the
# exact quantitative budget owner, and restore TLS across every execution lane.
runtime-spawn-context-propagation-test-smoke:
	CC="$(CC)" "$(BASH)" tests/parallel/runtime_spawn_context_propagation_smoke.sh

# C-leg runtime linkage modes (docs/190 C3): the PGY_RUNTIME_INLINE=1 opt-out
# and extern-as-default were both unexercised. Proves each mode is really that
# mode and that they agree on output.
runtime-inline-optout-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/runtime_inline_optout_smoke.sh

surface-boundary-hygiene-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/repo/surface_boundary_hygiene_smoke.sh

adversarial-input-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/security/adversarial_input_smoke.sh

native-pipeline-malformed-enum-progress-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/native_pipeline_malformed_enum_progress_owner.sh

emitted-c-warning-clean-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/emitted_c_warning_clean_smoke.sh

# Runtime-bitcode-ON backend-compare: builds the .bc and re-runs a
# representative compare shard with the inlined runtime enabled, so the
# bc-ON leg (where the docs/189 C4-C7 guards live) is verified, not just
# the bc-OFF leg CI has always run. Clang-gated; skips where clang is
# absent.
backend-compare-bc-on-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/backend_compare_bc_on_smoke.sh

# Aggregate for the docs/189 repair campaign (mirrors the parallel
# aggregate's one-wire-in-Linux-CI pattern).
redteam-repair-contract-test-smoke: \
		runtime-cache-identity-test-smoke \
		arena-ledger-test-smoke \
		region-arena-test-smoke \
		region-plan-unit-test-smoke \
		region-escape-unit-test-smoke \
		region-backend-wiring-test-smoke \
		runtime-context-test-smoke \
		runtime-inline-optout-test-smoke \
		surface-boundary-hygiene-test-smoke \
		adversarial-input-test-smoke \
		emitted-c-warning-clean-test-smoke \
		backend-compare-bc-on-test-smoke \
		parallel-join-test-smoke \
		selfhost-reachability-contract-test-smoke

artifact-atomic-runtime-test-smoke:
	"$(BASH)" tests/runtime/runtime_artifact_atomic_transaction_smoke.sh

artifact-atomic-transaction-test-smoke: artifact-atomic-runtime-test-smoke

ifeq ($(OS),Windows_NT)
grammar-examples-compile-test-smoke: $(PGY)
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/language/grammar_examples_compile_smoke.ps1 -PgyBin "$(abspath $(PGY))"
else
grammar-examples-compile-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/grammar_examples_compile_smoke.sh
endif

ifeq ($(OS),Windows_NT)
grammar-self-driver-test-smoke: self-host-compiler
	powershell.exe -NoProfile -ExecutionPolicy Bypass -File tests/language/grammar_self_driver_smoke.ps1 -DriverBin "$(abspath $(SELF_HOST_DRIVER))"
else
grammar-self-driver-test-smoke: self-host-compiler
	DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" "$(BASH)" tests/language/grammar_self_driver_smoke.sh
endif

stable-identity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/stable_identity_contract_smoke.sh

lexer-token-stream-anchor-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/lexer_token_stream_anchor_smoke.sh

source-module-graph-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/source_module_graph_smoke.sh

semantic-declaration-identity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/semantic_declaration_identity_smoke.sh

hir-routine-identity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/hir_routine_identity_smoke.sh

dir-domain-identity-test-smoke: $(RIR_TEST)
	RIR_TEST_BIN="$(abspath $(RIR_TEST))" "$(BASH)" tests/ir/dir_domain_identity_smoke.sh

dir-resource-flow-identity-test-smoke: $(DIR_TEST)
	DIR_TEST_BIN="$(abspath $(DIR_TEST))" "$(BASH)" tests/ir/dir_resource_flow_identity_smoke.sh

ifeq ($(EXEEXT),.exe)
VERIFIED_PROJECTION_PLAN_CC = PATH="$(PGY_WINDOWS_NATIVE_RUNTIME_PATH):$$PATH" $(CC)
else
VERIFIED_PROJECTION_PLAN_CC = $(CC)
endif

$(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT): \
		tests/proof/verified_projection_plan_probe.c \
		src/common/intent_observability_abi.c \
		src/compiler/compiler_result.c \
		src/compiler/verified_projection_plan.c \
		src/compiler/air/air_evidence_certificate.c \
		src/compiler/machine_layer_manifest.c \
		src/compiler/target_capability_contract.c
	"$(BASH)" -c "mkdir -p '$(BUILD_DIR)'"
	$(VERIFIED_PROJECTION_PLAN_CC) -std=c11 -Isrc tests/proof/verified_projection_plan_probe.c src/common/intent_observability_abi.c src/compiler/compiler_result.c src/compiler/verified_projection_plan.c src/compiler/air/air_evidence_certificate.c src/compiler/machine_layer_manifest.c src/compiler/target_capability_contract.c -o "$(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT)"

verified-projection-plan-test-smoke: $(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT)
	PGY_VERIFIED_PROJECTION_PLAN_PROBE="$(abspath $(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT))" \
		"$(BASH)" tests/proof/verified_projection_plan_smoke.sh

artifact-zone-plan-identity-test-smoke: $(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT)
	PGY_VERIFIED_PROJECTION_PLAN_PROBE="$(abspath $(BUILD_DIR)/verified_projection_plan_probe$(EXEEXT))" \
		"$(BASH)" tests/ir/artifact_zone_plan_identity_smoke.sh

$(TARGET_CAPABILITY_TEST): $(BUILD_DIR)/test_target_capability_contract.o \
		$(BUILD_DIR)/compiler/target_capability_contract.o | $(BIN_DIR)
	$(call pgy_link,)

target-capability-test-smoke: $(TARGET_CAPABILITY_TEST) $(PGY)
	PGY_TARGET_CAPABILITY_PROBE="$(abspath $(TARGET_CAPABILITY_TEST))" PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/ir/target_capability_projection_smoke.sh

$(MACHINE_LAYER_MANIFEST_TEST): $(BUILD_DIR)/test_machine_layer_manifest.o \
		$(BUILD_DIR)/compiler/machine_layer_manifest.o | $(BIN_DIR)
	$(call pgy_link,)

machine-layer-manifest-test-smoke: $(MACHINE_LAYER_MANIFEST_TEST)
	PGY_MACHINE_LAYER_MANIFEST_PROBE="$(abspath $(MACHINE_LAYER_MANIFEST_TEST))" \
		"$(BASH)" tests/ir/machine_layer_manifest_smoke.sh

verification-methodology-test-smoke:
	"$(BASH)" tests/proof/verification_methodology_smoke.sh

proof-spine-test-smoke:
	"$(BASH)" tests/proof/proof_spine_smoke.sh
	"$(BASH)" tests/proof/sot_authority_adequacy_smoke.sh
	"$(BASH)" tests/proof/sot_authority_edge_smoke.sh

sot-authority-adequacy-test-smoke:
	"$(BASH)" tests/proof/sot_authority_adequacy_smoke.sh

sot-authority-edge-test-smoke:
	"$(BASH)" tests/proof/sot_authority_edge_smoke.sh

self-host-preparation-test-smoke: self-host-preparation-contract-test-smoke self-host-preparation-parity-test-smoke

self-host-preparation-platform-test-smoke: self-host-preparation-contract-test-smoke self-host-preparation-platform-parity-test-smoke

self-host-preparation-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/native_pipeline_malformed_enum_progress_owner.sh
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/registry/callable_contract_vocabulary_smoke.sh
	"$(BASH)" tests/registry/mir_decl_field_kind_vocabulary_smoke.sh
	"$(BASH)" tests/registry/intent_observability_abi_registry_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/builtin_signature_registry_owner_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/statement_type_place_contract_parity.sh
	"$(BASH)" tests/self_hosted/gates/self_host_preparation_smoke.sh
	"$(BASH)" tests/self_hosted/gates/self_host_ci_profile_smoke.sh
	"$(BASH)" tests/self_hosted/parity/driver/self_host_fixed_point_profile_receipt_smoke.sh
	"$(BASH)" tests/self_hosted/gates/self_hosted_scaffold_smoke.sh
	"$(BASH)" tests/self_hosted/gates/self_hosted_component_contract_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/expression_surface_closure_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_manifest.sh
	"$(BASH)" tests/self_hosted/gates/self_host_hard_contract_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/numeric_payload_byte_projection_owner.sh
	"$(BASH)" tests/self_hosted/parity/semantic/semantic_enum_variant_builtin_collision_installed_owner.sh
	"$(BASH)" tests/self_hosted/parity/semantic/semantic_tagged_enum_payload_statement_type_installed_owner.sh
	"$(BASH)" tests/self_hosted/parity/semantic/semantic_tagged_enum_payload_variant_provenance_owner.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/enum_qualified_environment_fact_owner.sh
	"$(BASH)" tests/proof/sot_authority_adequacy_smoke.sh
	"$(BASH)" tests/proof/sot_authority_edge_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/self_host_compiler_world_contract_smoke.sh
	"$(BASH)" tests/self_hosted/mir_lower_tool_build.sh "$(MIR_LOWER_TOOL_DIR)"
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" "$(BASH)" tests/self_hosted/mir_resource_flow_identity_smoke.sh
	PGY_MIR_LOWER_TOOL_DIR="$(MIR_LOWER_TOOL_DIR)" "$(BASH)" tests/self_hosted/mir_loop_flow_summary_identity_smoke.sh
	PGY_FILESYSTEM_WALK_BACKENDS="$${PGY_FILESYSTEM_WALK_BACKENDS:-$(FILESYSTEM_WALK_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/filesystem_directory_walk_smoke.sh

self-host-preparation-platform-parser-parity-test-smoke: $(PGY)
	PGY_SELFHOST_PARSER_BACKENDS="$${PGY_SELFHOST_PARSER_BACKENDS:-$(SELFHOST_PARSER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/parser_parity.sh

self-host-preparation-platform-semantic-parity-test-smoke: $(PGY)
	PGY_SELFHOST_SEMANTIC_BACKENDS="$${PGY_SELFHOST_SEMANTIC_BACKENDS:-$(SELFHOST_SEMANTIC_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/semantic_parity.sh

self-host-preparation-platform-codegen-parity-test-smoke: $(PGY)
	PGY_SELFHOST_CODEGEN_BACKENDS="$${PGY_SELFHOST_CODEGEN_BACKENDS:-$(SELFHOST_CODEGEN_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_parity.sh

self-host-preparation-platform-driver-parity-test-smoke: $(PGY)
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_body_parity.sh

self-host-preparation-platform-parity-test-smoke: \
	self-host-preparation-platform-parser-parity-test-smoke \
	self-host-preparation-platform-semantic-parity-test-smoke \
	self-host-preparation-platform-codegen-parity-test-smoke \
	self-host-preparation-platform-driver-parity-test-smoke

self-host-preparation-parity-test-smoke: self-host-preparation-exhaustive-parity-test-smoke self-host-codegen-bootstrap-test-smoke self-host-driver-bootstrap-test-smoke self-host-hard-driver-rung2-parity-test-smoke $(SELFHOST_ONE_MIR_DUAL_BACKEND_GATE) $(SELFHOST_SCALAR_GRAPH_PLAN_GATE) $(SELFHOST_ONE_MIR_ARRAY_RETURN_GATE) $(SELFHOST_ONE_MIR_ARRAY_PARAM_GATE) $(SELFHOST_ONE_MIR_BOOL_LOGIC_GATE) $(SELFHOST_ONE_MIR_STRING_EQUALITY_GATE) $(SELFHOST_ONE_MIR_STRING_EQUALITY_CONCAT_GATE) $(SELFHOST_ONE_MIR_STRING_BUILTIN_PROGRAM_GATE) $(SELFHOST_ONE_MIR_STRUCT_ARGUMENT_GATE) $(SELFHOST_ONE_MIR_TAGGED_ENUM_PAYLOAD_GATE) $(SELFHOST_ROLE_OVERRIDE_REPLACEMENT_GATE)

self-host-preparation-exhaustive-parity-test-smoke: $(PGY) $(PGY_LSP) self-host-lsp self-host-driver-execution-action-optional-within-parity-test-smoke language-keyword-registry-test-smoke
	# Run the reached compiler-scale falsifier first so a projection regression
	# fails before the cumulative ledger/codegen budget is spent. This remains
	# the same C/LLVM positive and missing-fact-negative gate.
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/assignment_projection_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_json_validator_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_id_uniqueness_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_node_count_integrity_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_ref_live_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_ref_integrity_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_reachability_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/ast_read_surface_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_output_comparator_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/abi_layout_row_manifest_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/runtime_call_abi_row_manifest_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/target_capability_manifest_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/domain/sandbox_capability_manifest_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_emitter_contract_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_air_access_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_abi_layout_contract_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/compatibility_evolution_manifest_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/compatibility_evolution_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_output_tri_compare_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/diagnostic_catalog_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/doc_link_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/examples_inventory_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/lexer_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/linter_parity.sh
	PGY_SELFHOST_PARSER_BACKENDS="$${PGY_SELFHOST_PARSER_BACKENDS:-$(SELFHOST_PARSER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/parser_parity.sh
	PGY_SELFHOST_SEMANTIC_BACKENDS="$${PGY_SELFHOST_SEMANTIC_BACKENDS:-$(SELFHOST_SEMANTIC_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/semantic_parity.sh
	PGY_SELFHOST_SEMANTIC_BACKENDS="$${PGY_SELFHOST_SEMANTIC_BACKENDS:-$(SELFHOST_SEMANTIC_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/selfcheck_sources.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_ledger.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_incremental_cache_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_planner_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_run_group_runner.sh
	PGY_SELFHOST_CODEGEN_BACKENDS="$${PGY_SELFHOST_CODEGEN_BACKENDS:-$(SELFHOST_CODEGEN_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/initializer_projection_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/generic_return_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/wrapper_policy_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_policy_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/aggregate_field_policy_probe_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/gate_dashboard_parity.sh
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung0_parity.sh
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung1_parity.sh
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_body_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_analysis_admission_owner.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" PGY_SELF_LSP_BIN="$(abspath $(SELF_HOST_LSP))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_diagnostics_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_transport_frame_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_transport_stream_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_request_dispatch_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_response_emission_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_session_replay_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_document_store_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_session_state_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_hover_content_parity.sh
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
	"$(BASH)" tests/self_hosted/parity/lsp/lsp_live_session_owner.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_json_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/module_manifest_resolver_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/production_c_size_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/production_header_size_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/runtime_boundary_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/stable_subset_section_checker_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/stdlib_dispatch_inventory_checker_parity.sh

self-host-runtime-boundary-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/runtime_boundary_checker_parity.sh

self-host-air-graph-consumer-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_json_validator_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_id_uniqueness_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_node_count_integrity_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_ref_live_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_ref_integrity_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/air_graph_reachability_parity.sh

self-host-diagnostic-catalog-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/diagnostic_catalog_checker_parity.sh

self-host-ast-read-surface-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/ast_read_surface_checker_parity.sh

self-host-semantic-parity-test-smoke: $(PGY)
	PGY_SELFHOST_SEMANTIC_BACKENDS="$${PGY_SELFHOST_SEMANTIC_BACKENDS:-$(SELFHOST_SEMANTIC_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/semantic_parity.sh

self-host-semantic-selfcheck-test-smoke: $(PGY)
	PGY_SELFHOST_SEMANTIC_BACKENDS="$${PGY_SELFHOST_SEMANTIC_BACKENDS:-$(SELFHOST_SEMANTIC_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/selfcheck_sources.sh

self-host-completeness-smoke: $(if $(PGY_BIN),,$(PGY))
	PGY_BIN="$${PGY_BIN:-$(abspath $(PGY))}" "$(BASH)" tests/self_hosted/parity/semantic/completeness_ledger.sh

self-host-completeness-incremental-cache-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_incremental_cache_parity.sh

self-host-completeness-impact-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_manifest.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_planner_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_run_group_runner.sh

self-host-completeness-impact-planner-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_planner_parity.sh

self-host-completeness-impact-runner-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_run_group_runner.sh

self-host-preparation-impact-test-smoke: $(PGY)
	PGY_SELFHOST_IMPACT_RUNNER_REQUIRE_CHANGED_PATHS=1 \
	PGY_SELFHOST_IMPACT_RUNNER_MAX_GROUPS=all \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/completeness_impact_run_group_runner.sh

self-host-preparation-impact-changed-paths-test-smoke: $(PGY)
	PGY_SELFHOST_IMPACT_CHANGED_PATHS="tests/self_hosted/gates/self_hosted_component_contract_smoke.sh" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" scripts/self_host_impact_changed_paths.sh

self-host-linter-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/linter_parity.sh

self-host-backend-tri-compare-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_output_tri_compare_parity.sh

self-host-backend-tri-compare-extended-test-smoke: $(PGY)
	PGY_BACKEND_TRI_COMPARE_SUITE=extended PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_output_tri_compare_parity.sh

self-host-lexer-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/lexer_parity.sh

self-host-lex-minimal-parity-test-smoke: self-host-lexer-parity-test-smoke

self-host-parser-parity-test-smoke: $(PGY)
	PGY_SELFHOST_PARSER_BACKENDS="$${PGY_SELFHOST_PARSER_BACKENDS:-$(SELFHOST_PARSER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" \
	"$(BASH)" tests/self_hosted/parity/frontend/parser_parity.sh

self-host-driver-execution-action-optional-within-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	"$(BASH)" tests/self_hosted/parity/driver/driver_execution_action_optional_within_parity.sh

.PHONY: self-host-driver-source-c-execution-action-test-smoke
self-host-driver-source-c-execution-action-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_source_c_execution_action_gate.sh

self-host-codegen-parity-test-smoke: $(PGY)
	PGY_SELFHOST_CODEGEN_BACKENDS="$${PGY_SELFHOST_CODEGEN_BACKENDS:-$(SELFHOST_CODEGEN_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_parity.sh

self-host-codegen-role-receiver-admission-test-smoke:
	PGY_SELFHOST_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
	"$(BASH)" tests/self_hosted/parity/codegen/codegen_role_receiver_admission_owner.sh

self-host-codegen-assignment-projection-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/assignment_projection_probe_parity.sh

self-host-initializer-projection-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/initializer_projection_probe_parity.sh

self-host-generic-return-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/generic_return_probe_parity.sh

self-host-wrapper-policy-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/wrapper_policy_probe_parity.sh

self-host-collection-policy-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_policy_probe_parity.sh

self-host-aggregate-field-policy-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/aggregate_field_policy_probe_parity.sh

self-host-expression-surface-closed-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/expression_surface_closure_probe_parity.sh

self-host-gate-dashboard-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/gate_dashboard_parity.sh

self-host-gate-dashboard: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/gate_dashboard_runner.sh

.PHONY: self-host-initializer-projection-parity-test-smoke self-host-generic-return-parity-test-smoke
.PHONY: self-host-wrapper-policy-parity-test-smoke
.PHONY: self-host-collection-policy-parity-test-smoke
.PHONY: self-host-aggregate-field-policy-parity-test-smoke
.PHONY: self-host-expression-surface-closed-test-smoke
.PHONY: self-host-gate-dashboard-parity-test-smoke self-host-gate-dashboard

self-host-codegen-bootstrap-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_bootstrap.sh
	PGY_TEST_BACKENDS="$(if $(filter 1,$(LLVM_ENABLED)),c llvm,c)" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/foreach_slice_codegen_source_owner.sh

self-host-builtin-signature-registry-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/builtin_signature_registry_owner_parity.sh

self-host-codegen-bootstrap-seed-test-smoke: $(PGY)
	PGY_SELFHOST_CODEGEN_SEED_ONLY=1 PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_bootstrap.sh

.PHONY: asan-uaf-witness-test-smoke

self-host-driver-bootstrap-test-smoke: self-host-codegen-bootstrap-seed-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_bootstrap.sh

.PHONY: self-host-driver-fixed-point-receipt-test-smoke
self-host-driver-fixed-point-receipt-test-smoke:
	"$(BASH)" tests/self_hosted/parity/driver/self_host_driver_fixed_point_receipt_smoke.sh
	"$(BASH)" tests/self_hosted/parity/driver/self_host_driver_source_artifact_receipt_smoke.sh

.PHONY: self-host-fixed-point-profile-receipt-test-smoke
self-host-fixed-point-profile-receipt-test-smoke:
	"$(BASH)" tests/self_hosted/parity/driver/self_host_fixed_point_profile_receipt_smoke.sh

.PHONY: self-host-codegen-seed-receipt-test-smoke
self-host-codegen-seed-receipt-test-smoke:
	"$(BASH)" tests/self_hosted/parity/codegen/codegen_bootstrap_seed_receipt_smoke.sh

self-host-one-mir-dual-backend-projection-test-smoke: self-host-driver-bootstrap-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_dual_backend_projection.sh

self-host-direct-mir-scalar-multi-routine-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_multi_routine_owner.sh

self-host-direct-mir-scalar-option-int-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_option_int_owner.sh

self-host-direct-mir-scalar-bool-sub-equals-short-circuit-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_bool_sub_equals_short_circuit_owner.sh

self-host-direct-mir-scalar-option-bool-equality-short-circuit-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_option_bool_equality_short_circuit_owner.sh

self-host-direct-mir-scalar-option-string-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_option_string_owner.sh

self-host-direct-mir-scalar-option-bool-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_option_bool_owner.sh

self-host-direct-mir-scalar-two-int-nominal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_two_int_nominal_owner.sh

self-host-direct-mir-scalar-logical-record-option-int-field-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_option_int_field_owner.sh

self-host-direct-mir-scalar-logical-record-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_owner.sh

.PHONY: self-host-direct-mir-physical-record-return-test-smoke
self-host-direct-mir-physical-record-return-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_physical_record_return_owner.sh

self-host-direct-mir-option-record-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_option_record_owner.sh

self-host-direct-mir-scalar-recursive-logical-record-phi-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_recursive_logical_record_phi_owner.sh

self-host-direct-mir-scalar-zero-parameter-callable-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_zero_parameter_callable_owner.sh

self-host-direct-mir-scalar-array-int-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_int_value_result_owner.sh

self-host-direct-mir-scalar-array-int-value-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_int_value_parameter_owner.sh

self-host-direct-mir-scalar-array-string-value-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_value_parameter_owner.sh

self-host-direct-mir-scalar-set-string-value-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_set_string_value_parameter_owner.sh

self-host-direct-mir-scalar-array-string-readonly-ref-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_readonly_ref_owner.sh

self-host-direct-mir-scalar-entrypoint-early-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_entrypoint_early_return_owner.sh

self-host-direct-mir-scalar-namespace-internal-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_namespace_internal_call_owner.sh

self-host-direct-mir-scalar-array-string-value-result-void-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_value_result_void_owner.sh

self-host-direct-mir-scalar-owned-array-string-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_owned_array_string_return_owner.sh

self-host-direct-mir-scalar-owned-string-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_owned_string_parameter_owner.sh

self-host-direct-mir-owned-string-argument-source-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_string_argument_source.sh

.PHONY: self-host-direct-mir-owned-string-argument-source-test-smoke

self-host-direct-mir-scalar-owned-array-string-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_owned_array_string_parameter_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_string_call_result_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_string_result_composition.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_CC="$(CC)" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_string_reachable_proof.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		PGY_SELFHOST_CC="$(CC)" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_string_scalar_projection.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_non_entrypoint_owned_array_string_parameter_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_multiple_owned_array_string_parameters_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_alternative_owned_array_string_parameter_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_array_string_callee_identity_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_array_string_terminal_flow_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_array_string_sealed_flow_owner.sh

.PHONY: self-host-cfg-identity-digest-test-smoke
self-host-cfg-identity-digest-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_cfg_identity_digest_owner.sh

.PHONY: self-host-direct-mir-array-int-readonly-ref-test-smoke
self-host-direct-mir-array-int-readonly-ref-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_array_int_readonly_ref_owner.sh

.PHONY: self-host-intent-participant-readonly-query-test-smoke
self-host-intent-participant-readonly-query-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_participant_readonly_query_owner.sh

.PHONY: self-host-compiler-readonly-query-test-smoke
self-host-compiler-readonly-query-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/compiler_readonly_query_owner.sh

.PHONY: self-host-call-spine-root-projection-test-smoke
self-host-call-spine-root-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/call_spine_root_projection_owner.sh

.PHONY: self-host-logical-record-shape-query-test-smoke
self-host-logical-record-shape-query-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/mir/logical_record_shape_query_owner.sh
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/mir/logical_record_validation_receipt_owner.sh
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/mir/enum_validation_receipt_owner.sh

.PHONY: self-host-logical-record-constructor-query-test-smoke
self-host-logical-record-constructor-query-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/mir/logical_record_constructor_query_owner.sh

.PHONY: self-host-direct-mir-signed-integer-to-string-test-smoke
self-host-direct-mir-signed-integer-to-string-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_signed_integer_to_string_owner.sh

.PHONY: self-host-direct-mir-utf8-string-literal-test-smoke
self-host-direct-mir-utf8-string-literal-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_utf8_string_literal_owner.sh

self-host-array-named-value-boundary-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_array_named_value_boundary_owner.sh

self-host-owned-sequence-named-value-boundary-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_sequence_named_value_boundary_owner.sh

self-host-contextual-collection-constructor-argument-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_contextual_collection_constructor_argument_owner.sh

self-host-direct-mir-scalar-logical-record-collection-fields-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_collection_fields_owner.sh

self-host-direct-mir-scalar-nested-logical-record-array-bool-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_nested_logical_record_array_bool_return_owner.sh

self-host-direct-mir-scalar-array-int-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_int_return_owner.sh

self-host-direct-mir-scalar-long-literal-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_literal_return_owner.sh

self-host-direct-mir-scalar-bool-array-string-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_bool_array_string_value_result_owner.sh

self-host-direct-mir-scalar-logical-record-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_value_result_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_branch_member_rebind_owner.sh

self-host-direct-mir-scalar-readonly-logical-record-single-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_readonly_logical_record_single_value_result_owner.sh

self-host-direct-mir-scalar-direct-scalar-callable-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_direct_scalar_callable_owner.sh

self-host-direct-mir-scalar-value-parameter-rebind-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_value_parameter_rebind_owner.sh

self-host-direct-mir-scalar-int-comparison-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_int_comparison_owner.sh

self-host-direct-mir-scalar-array-index-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_index_owner.sh

self-host-direct-mir-scalar-void-process-exit-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_void_process_exit_owner.sh

self-host-direct-mir-scalar-populated-array-int-literal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_populated_array_int_literal_owner.sh

self-host-direct-mir-scalar-populated-array-bool-literal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_populated_array_bool_literal_owner.sh

self-host-direct-mir-scalar-array-mutation-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_mutation_owner.sh

self-host-direct-mir-scalar-array-int-value-result-indexed-assignment-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_int_value_result_indexed_assignment_owner.sh

self-host-direct-mir-scalar-array-string-dynamic-indexed-assignment-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_dynamic_indexed_assignment_owner.sh

self-host-direct-mir-scalar-nested-logical-record-array-string-indexed-assignment-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_nested_logical_record_array_string_indexed_assignment_owner.sh

self-host-direct-mir-scalar-value-result-logical-record-array-int-indexed-assignment-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_value_result_logical_record_array_int_indexed_assignment_owner.sh

self-host-direct-mir-scalar-local-array-int-indexed-direct-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_local_array_int_indexed_direct_call_owner.sh

self-host-direct-mir-scalar-collection-phi-value-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_collection_phi_value_owner.sh

self-host-direct-mir-scalar-program-control-transfer-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_program_control_transfer_owner.sh

self-host-direct-mir-scalar-logical-record-array-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_array_value_result_owner.sh

self-host-direct-mir-scalar-logical-record-array-record-input-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_array_record_input_owner.sh

self-host-direct-mir-scalar-logical-record-array-element-input-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_array_element_input_owner.sh

self-host-direct-mir-scalar-int-two-array-string-value-result-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_int_two_array_string_value_result_owner.sh

.PHONY: self-host-direct-mir-scalar-owned-array-bool-return-lifetime-test-smoke
self-host-direct-mir-scalar-owned-array-bool-return-lifetime-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_owned_array_bool_return_lifetime_owner.sh

self-host-direct-mir-scalar-graph-plan-test-smoke: \
	self-host-direct-mir-scalar-owned-array-bool-return-lifetime-test-smoke

self-host-direct-mir-composable-logical-record-return-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_composable_logical_record_return_owner.sh

.PHONY: self-host-direct-mir-composable-logical-record-return-test-smoke

self-host-direct-mir-scalar-logical-record-array-value-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_logical_record_array_value_parameter_owner.sh

self-host-direct-mir-scalar-payload-free-enum-parameter-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_payload_free_enum_parameter_owner.sh

.PHONY: self-host-direct-mir-scalar-enum-readonly-ref-test-smoke
self-host-direct-mir-scalar-enum-readonly-ref-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_enum_readonly_ref_owner.sh

self-host-direct-mir-scalar-graph-plan-test-smoke: \
	self-host-direct-mir-scalar-enum-readonly-ref-test-smoke

.PHONY: self-host-direct-mir-scalar-payload-enum-match-binding-test-smoke

self-host-direct-mir-scalar-payload-enum-match-binding-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_payload_enum_match_binding_owner.sh

self-host-direct-mir-scalar-process-args-direct-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_process_args_direct_call_owner.sh

self-host-direct-mir-scalar-dir-walk-direct-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_dir_walk_direct_call_owner.sh

self-host-direct-mir-scalar-file-exists-direct-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_file_exists_direct_call_owner.sh

self-host-direct-mir-scalar-read-file-direct-call-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_read_file_direct_call_owner.sh

self-host-direct-mir-scalar-array-string-nested-expression-literal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_nested_expression_literal_owner.sh

self-host-direct-mir-scalar-array-string-formal-literal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_formal_literal_owner.sh
.PHONY: self-host-direct-mir-scalar-array-string-formal-literal-test-smoke

self-host-direct-mir-scalar-array-string-local-literal-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_array_string_local_literal_owner.sh
.PHONY: self-host-direct-mir-scalar-array-string-local-literal-test-smoke

self-host-direct-mir-scalar-int-multiply-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_int_multiply_owner.sh

self-host-direct-mir-document-admission-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_document_admission_owner.sh
.PHONY: self-host-direct-mir-document-admission-test-smoke

self-host-direct-mir-scalar-int-divide-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_int_divide_owner.sh

self-host-direct-mir-scalar-long-remainder-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_remainder_owner.sh

self-host-direct-mir-scalar-long-addition-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_addition_owner.sh

self-host-direct-mir-scalar-long-multiplication-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_multiplication_owner.sh

self-host-direct-mir-scalar-long-subtraction-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_subtraction_owner.sh

self-host-direct-mir-scalar-int-to-long-cast-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_int_to_long_cast_owner.sh

self-host-direct-mir-scalar-long-division-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_division_owner.sh

self-host-direct-mir-scalar-long-phi-value-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_phi_value_owner.sh

self-host-direct-mir-scalar-long-greater-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_long_greater_owner.sh

self-host-direct-mir-scalar-program-routine-admission-diagnostic-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_program_routine_admission_diagnostic_owner.sh

self-host-direct-mir-inferred-option-local-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_inferred_option_local_owner.sh

self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-multi-routine-test-smoke self-host-direct-mir-scalar-option-int-test-smoke self-host-direct-mir-scalar-option-string-test-smoke self-host-direct-mir-scalar-option-bool-test-smoke self-host-direct-mir-scalar-two-int-nominal-test-smoke self-host-direct-mir-scalar-logical-record-test-smoke self-host-direct-mir-option-record-test-smoke self-host-direct-mir-scalar-recursive-logical-record-phi-test-smoke self-host-direct-mir-scalar-zero-parameter-callable-test-smoke self-host-direct-mir-scalar-array-int-value-result-test-smoke self-host-direct-mir-scalar-array-int-value-parameter-test-smoke self-host-direct-mir-scalar-array-string-value-parameter-test-smoke self-host-direct-mir-scalar-array-string-value-result-void-test-smoke self-host-direct-mir-scalar-owned-array-string-return-test-smoke self-host-direct-mir-scalar-logical-record-collection-fields-test-smoke self-host-direct-mir-scalar-nested-logical-record-array-bool-return-test-smoke self-host-direct-mir-scalar-array-int-return-test-smoke self-host-direct-mir-scalar-long-literal-return-test-smoke self-host-direct-mir-scalar-bool-array-string-value-result-test-smoke self-host-direct-mir-scalar-logical-record-value-result-test-smoke self-host-direct-mir-scalar-void-process-exit-test-smoke self-host-direct-mir-scalar-populated-array-int-literal-test-smoke self-host-direct-mir-scalar-logical-record-array-value-result-test-smoke self-host-direct-mir-scalar-logical-record-array-record-input-test-smoke self-host-direct-mir-scalar-logical-record-array-element-input-test-smoke self-host-direct-mir-scalar-int-two-array-string-value-result-test-smoke self-host-direct-mir-composable-logical-record-return-test-smoke self-host-direct-mir-scalar-logical-record-array-value-parameter-test-smoke self-host-direct-mir-scalar-payload-free-enum-parameter-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-int-multiply-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-document-admission-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-logical-record-option-int-field-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-int-divide-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-remainder-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-addition-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-multiplication-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-subtraction-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-int-to-long-cast-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-division-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-phi-value-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-long-greater-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-program-routine-admission-diagnostic-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-inferred-option-local-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-set-string-value-parameter-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-string-readonly-ref-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-entrypoint-early-return-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-namespace-internal-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-owned-string-parameter-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-owned-string-argument-source-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-owned-array-string-parameter-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-array-named-value-boundary-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-owned-sequence-named-value-boundary-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-contextual-collection-constructor-argument-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-readonly-logical-record-single-value-result-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-direct-scalar-callable-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-value-parameter-rebind-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-int-comparison-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-index-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-mutation-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-int-value-result-indexed-assignment-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-string-dynamic-indexed-assignment-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-nested-logical-record-array-string-indexed-assignment-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-value-result-logical-record-array-int-indexed-assignment-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-local-array-int-indexed-direct-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-collection-phi-value-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-program-control-transfer-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-bool-sub-equals-short-circuit-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-option-bool-equality-short-circuit-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-process-args-direct-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-dir-walk-direct-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-file-exists-direct-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-read-file-direct-call-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-string-nested-expression-literal-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-one-mir-string-indexof-projection-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-one-mir-string-collection-builtin-projection-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-string-formal-literal-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-array-string-local-literal-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-direct-mir-scalar-populated-array-bool-literal-test-smoke
.PHONY: self-host-direct-mir-scalar-graph-plan-test-smoke self-host-direct-mir-scalar-option-string-test-smoke self-host-direct-mir-scalar-option-bool-test-smoke self-host-direct-mir-scalar-two-int-nominal-test-smoke self-host-direct-mir-scalar-logical-record-test-smoke self-host-direct-mir-scalar-recursive-logical-record-phi-test-smoke self-host-direct-mir-scalar-zero-parameter-callable-test-smoke self-host-direct-mir-scalar-array-int-value-result-test-smoke self-host-direct-mir-scalar-array-int-value-parameter-test-smoke self-host-direct-mir-scalar-array-string-value-parameter-test-smoke self-host-direct-mir-scalar-array-string-value-result-void-test-smoke self-host-direct-mir-scalar-owned-array-string-return-test-smoke self-host-direct-mir-scalar-logical-record-collection-fields-test-smoke self-host-direct-mir-scalar-nested-logical-record-array-bool-return-test-smoke self-host-direct-mir-scalar-array-int-return-test-smoke self-host-direct-mir-scalar-long-literal-return-test-smoke self-host-direct-mir-scalar-bool-array-string-value-result-test-smoke self-host-direct-mir-scalar-logical-record-value-result-test-smoke self-host-direct-mir-scalar-void-process-exit-test-smoke self-host-direct-mir-scalar-populated-array-int-literal-test-smoke self-host-direct-mir-scalar-logical-record-array-value-result-test-smoke self-host-direct-mir-scalar-logical-record-array-record-input-test-smoke self-host-direct-mir-scalar-logical-record-array-element-input-test-smoke self-host-direct-mir-scalar-int-two-array-string-value-result-test-smoke self-host-direct-mir-scalar-logical-record-array-value-parameter-test-smoke self-host-direct-mir-scalar-payload-free-enum-parameter-test-smoke
.PHONY: self-host-direct-mir-scalar-logical-record-option-int-field-test-smoke
.PHONY: self-host-direct-mir-scalar-owned-string-parameter-test-smoke
.PHONY: self-host-direct-mir-scalar-owned-array-string-parameter-test-smoke
.PHONY: self-host-array-named-value-boundary-test-smoke
.PHONY: self-host-owned-sequence-named-value-boundary-test-smoke
.PHONY: self-host-contextual-collection-constructor-argument-test-smoke
.PHONY: self-host-direct-mir-scalar-readonly-logical-record-single-value-result-test-smoke
.PHONY: self-host-direct-mir-scalar-direct-scalar-callable-test-smoke
.PHONY: self-host-direct-mir-scalar-value-parameter-rebind-test-smoke
.PHONY: self-host-direct-mir-scalar-int-comparison-test-smoke
.PHONY: self-host-direct-mir-scalar-array-index-test-smoke
.PHONY: self-host-direct-mir-scalar-populated-array-bool-literal-test-smoke
.PHONY: self-host-direct-mir-scalar-array-mutation-test-smoke
.PHONY: self-host-direct-mir-scalar-array-int-value-result-indexed-assignment-test-smoke
.PHONY: self-host-direct-mir-scalar-array-string-dynamic-indexed-assignment-test-smoke
.PHONY: self-host-direct-mir-scalar-nested-logical-record-array-string-indexed-assignment-test-smoke
.PHONY: self-host-direct-mir-scalar-value-result-logical-record-array-int-indexed-assignment-test-smoke
.PHONY: self-host-direct-mir-scalar-local-array-int-indexed-direct-call-test-smoke
.PHONY: self-host-direct-mir-scalar-collection-phi-value-test-smoke
.PHONY: self-host-direct-mir-scalar-int-multiply-test-smoke
.PHONY: self-host-direct-mir-scalar-int-divide-test-smoke
.PHONY: self-host-direct-mir-scalar-long-remainder-test-smoke
.PHONY: self-host-direct-mir-scalar-long-addition-test-smoke
.PHONY: self-host-direct-mir-scalar-long-multiplication-test-smoke
.PHONY: self-host-direct-mir-scalar-long-subtraction-test-smoke
.PHONY: self-host-direct-mir-scalar-int-to-long-cast-test-smoke
.PHONY: self-host-direct-mir-scalar-long-division-test-smoke
.PHONY: self-host-direct-mir-scalar-long-phi-value-test-smoke
.PHONY: self-host-direct-mir-scalar-long-greater-test-smoke
.PHONY: self-host-direct-mir-scalar-program-routine-admission-diagnostic-test-smoke
.PHONY: self-host-direct-mir-inferred-option-local-test-smoke
.PHONY: self-host-direct-mir-scalar-set-string-value-parameter-test-smoke
.PHONY: self-host-direct-mir-scalar-array-string-readonly-ref-test-smoke
.PHONY: self-host-direct-mir-scalar-entrypoint-early-return-test-smoke
.PHONY: self-host-direct-mir-scalar-namespace-internal-call-test-smoke
.PHONY: self-host-direct-mir-scalar-program-control-transfer-test-smoke
.PHONY: self-host-direct-mir-scalar-bool-sub-equals-short-circuit-test-smoke
.PHONY: self-host-direct-mir-scalar-option-bool-equality-short-circuit-test-smoke
.PHONY: self-host-direct-mir-scalar-process-args-direct-call-test-smoke
.PHONY: self-host-direct-mir-scalar-dir-walk-direct-call-test-smoke
.PHONY: self-host-direct-mir-scalar-file-exists-direct-call-test-smoke
.PHONY: self-host-direct-mir-scalar-read-file-direct-call-test-smoke
.PHONY: self-host-direct-mir-scalar-array-string-nested-expression-literal-test-smoke
.PHONY: self-host-direct-mir-option-record-test-smoke
.PHONY: self-host-one-mir-string-indexof-projection-test-smoke
.PHONY: self-host-one-mir-string-collection-builtin-projection-test-smoke

self-host-one-mir-option-match-projection-test-smoke: self-host-driver-bootstrap-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_option_match_projection.sh

self-host-one-mir-array-return-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_array_return_projection.sh

self-host-one-mir-array-param-projection-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_array_param_projection.sh

self-host-one-mir-bool-logic-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_bool_logic_projection.sh

self-host-one-mir-string-equality-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_equality_projection.sh

self-host-one-mir-string-equality-concat-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_equality_concat_projection.sh

self-host-one-mir-string-builtin-program-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_builtin_program_projection.sh

self-host-one-mir-string-indexof-projection-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_indexof_projection.sh

self-host-one-mir-string-collection-builtin-projection-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_collection_builtin_projection.sh

self-host-scalar-cfg-routine-partition-test-smoke:
	"$(BASH)" tests/self_hosted/parity/mir/scalar_cfg_routine_partition_owner.sh

self-host-expression-graph-identity-carriage-test-smoke:
	"$(BASH)" tests/self_hosted/parity/mir/expression_graph_identity_carriage_owner.sh

self-host-one-mir-struct-argument-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/one_mir/one_mir_struct_argument_projection.sh

self-host-one-mir-tagged-enum-payload-projection-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_tagged_enum_payload_projection.sh

self-host-role-override-replacement-test-smoke: self-host-one-mir-struct-argument-projection-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/role_override_mir_replacement.sh

self-host-default-llvm-replacement-test-smoke: $(PGY) self-host-installed-driver-cli-mode-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/default_llvm_installed_self_host_owner.sh

.PHONY: self-host-one-mir-dual-backend-projection-test-smoke self-host-direct-mir-scalar-multi-routine-test-smoke self-host-direct-mir-scalar-option-int-test-smoke self-host-one-mir-option-match-projection-test-smoke self-host-one-mir-array-return-projection-test-smoke self-host-one-mir-array-param-projection-test-smoke self-host-one-mir-bool-logic-projection-test-smoke self-host-one-mir-string-equality-projection-test-smoke self-host-one-mir-string-equality-concat-projection-test-smoke self-host-one-mir-string-builtin-program-projection-test-smoke self-host-scalar-cfg-routine-partition-test-smoke self-host-expression-graph-identity-carriage-test-smoke self-host-one-mir-struct-argument-projection-test-smoke self-host-one-mir-tagged-enum-payload-projection-test-smoke self-host-role-override-replacement-test-smoke self-host-default-llvm-replacement-test-smoke

self-host-driver-bootstrap-full-test-smoke: self-host-codegen-bootstrap-seed-test-smoke
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass -File scripts/measure_build_pressure.ps1 \
		-Label self-host-driver-fixpoint -Command "$(MAKE)" \
		-Arguments self-host-driver-bootstrap-full-pressure-body-test-smoke \
		-LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit; \
	elif [ "$${OS:-}" = "Windows_NT" ]; then \
		echo "[self-host-driver-bootstrap] Windows full fixpoint requires the PowerShell pressure owner" >&2; \
		exit 1; \
	else \
		PGY_SELFHOST_DRIVER_FULL_FIXPOINT=1 PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_bootstrap.sh; \
	fi

self-host-driver-bootstrap-full-pressure-body-test-smoke:
	@if [ "$${PGY_BUILD_PRESSURE_ACTIVE:-0}" != "1" ]; then \
		echo "[self-host-driver-bootstrap] full pressure body requires measure_build_pressure.ps1" >&2; \
		exit 1; \
	fi
	PGY_SELFHOST_DRIVER_FULL_FIXPOINT=1 PGY_BIN="$(abspath $(PGY))" \
	"$(BASH)" tests/self_hosted/parity/driver/driver_bootstrap.sh

PGY_SELFHOST_DRIVER_MIR_SHARD_TIMEOUT_SEC ?= 300
self-host-driver-full-mir-seed-pressure-shard-test-smoke:
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass \
		-File scripts/measure_build_pressure.ps1 \
		-Label self-host-driver-full-mir-seed-shard -Command "$(MAKE)" \
		-Arguments self-host-driver-full-mir-seed-pressure-shard-body-test-smoke \
		-LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit \
		-TimeoutSec $(PGY_SELFHOST_DRIVER_MIR_SHARD_TIMEOUT_SEC); \
	else \
		echo "[self-host-driver-full-mir-shard] PowerShell pressure owner is required" >&2; \
		exit 1; \
	fi

self-host-driver-full-mir-seed-pressure-shard-body-test-smoke:
	@if [ "$${PGY_BUILD_PRESSURE_ACTIVE:-0}" != "1" ]; then \
		echo "[self-host-driver-full-mir-shard] body requires measure_build_pressure.ps1" >&2; \
		exit 1; \
	fi
	"$(BASH)" tests/self_hosted/parity/driver/driver_full_mir_seed_pressure_shard.sh

.PHONY: self-host-driver-full-mir-seed-pressure-shard-test-smoke
.PHONY: self-host-driver-full-mir-seed-pressure-shard-body-test-smoke

PGY_SELFHOST_DRIVER_MIR_CONSUMER_TIMEOUT_SEC ?= 300
self-host-driver-full-mir-consumer-pressure-shard-test-smoke:
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass \
		-File scripts/measure_build_pressure.ps1 \
		-Label self-host-driver-full-mir-consumer-shard -Command "$(MAKE)" \
		-Arguments self-host-driver-full-mir-consumer-pressure-shard-body-test-smoke \
		-LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit \
		-TimeoutSec $(PGY_SELFHOST_DRIVER_MIR_CONSUMER_TIMEOUT_SEC); \
	else \
		echo "[self-host-driver-full-mir-consumer-shard] PowerShell pressure owner is required" >&2; \
		exit 1; \
	fi

self-host-driver-full-mir-consumer-pressure-shard-body-test-smoke:
	@if [ "$${PGY_BUILD_PRESSURE_ACTIVE:-0}" != "1" ]; then \
		echo "[self-host-driver-full-mir-consumer-shard] body requires measure_build_pressure.ps1" >&2; \
		exit 1; \
	fi
	"$(BASH)" tests/self_hosted/parity/driver/driver_full_mir_consumer_pressure_shard.sh

.PHONY: self-host-driver-full-mir-consumer-pressure-shard-test-smoke
.PHONY: self-host-driver-full-mir-consumer-pressure-shard-body-test-smoke

# Which self-hosted policy owners the integrated driver can already eat, and
# which it cannot yet -- pinned both ways so bootstrap coverage neither rots
# nor grows unrecorded. Consumes the driver-bootstrap artifacts.
self-host-bootstrap-policy-corpus-test-smoke: self-host-driver-bootstrap-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/selfhost_bootstrap_policy_corpus_smoke.sh

self-host-driver-rung0-parity-test-smoke: $(PGY)
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung0_parity.sh

self-host-driver-rung1-parity-test-smoke: $(PGY)
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung1_parity.sh

self-host-driver-rung2-body-parity-test-smoke: $(PGY)
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_body_parity.sh

self-host-llvm-option-member-assignment-context-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" \
		tests/self_hosted/parity/codegen/llvm_option_member_assignment_context_owner.sh

.PHONY: self-host-llvm-option-member-assignment-context-test-smoke

self-host-llvm-intent-value-argument-abi-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" \
		tests/self_hosted/parity/codegen/llvm_intent_value_argument_abi_owner.sh

.PHONY: self-host-llvm-intent-value-argument-abi-test-smoke

self-host-generic-default-contract-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/generic_default_contracts_parser_parity.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_generic_default_contract_parity.sh

.PHONY: self-host-generic-default-contract-parity-test-smoke

self-host-hard-driver-rung2-parity-test-smoke: self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/match_scrutinee_single_evaluation_owner.sh
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
	PGY_SELFHOST_DRIVER_BACKENDS=hard \
	PGY_SELFHOST_DRIVER_MIR_FIXTURE_FILTER="$${PGY_SELFHOST_DRIVER_MIR_FIXTURE_FILTER:-$(SELFHOST_HARD_DRIVER_FRONTIER)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/driver_rung2_body_parity.sh
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" \
		tests/self_hosted/parity/domain/domain_runtime_assignment_execution_owner.sh

self-host-world-tobject-query-test-smoke: self-host-compiler
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" \
		tests/self_hosted/parity/domain/world_tobject_projection_query_owner.sh

self-host-hard-driver-rung2-parity-full-test-smoke: self-host-compiler
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
	PGY_SELFHOST_DRIVER_BACKENDS=hard PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_rung2_body_parity.sh

self-host-mir-abi-first-test-smoke: $(PGY)
	PGY_SELFHOST_DRIVER_BACKENDS="$${PGY_SELFHOST_DRIVER_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_abi_first_lane.sh

self-host-lsp-diagnostics-parity-test-smoke: $(PGY) $(PGY_LSP) self-host-lsp
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
	PGY_SELF_LSP_BIN="$(abspath $(SELF_HOST_LSP))" \
	"$(BASH)" tests/self_hosted/parity/lsp/lsp_diagnostics_parity.sh

self-host-lsp-transport-frame-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_transport_frame_parity.sh

self-host-lsp-transport-stream-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_transport_stream_parity.sh

self-host-lsp-request-dispatch-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_request_dispatch_parity.sh

self-host-lsp-response-emission-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_response_emission_parity.sh

self-host-lsp-session-replay-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_session_replay_parity.sh

self-host-lsp-document-store-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_document_store_parity.sh
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_document_latest_publication_parity.sh

self-host-lsp-session-state-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_session_state_parity.sh

self-host-lsp-hover-content-parity-test-smoke: $(PGY)
	PGY_SELFHOST_LSP_BACKENDS="$${PGY_SELFHOST_LSP_BACKENDS:-$(SELFHOST_DRIVER_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/lsp/lsp_hover_content_parity.sh

self-host-lsp-live-session-parity-test-smoke: $(PGY) $(PGY_LSP)
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
	"$(BASH)" tests/self_hosted/parity/lsp/lsp_live_session_owner.sh

self-host-abi-layout-row-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/abi_layout_row_manifest_parity.sh

self-host-runtime-call-abi-row-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/runtime_call_abi_row_manifest_parity.sh

self-host-target-capability-envelope-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/target_capability_manifest_parity.sh

self-host-sandbox-capability-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/domain/sandbox_capability_manifest_parity.sh

self-host-backend-emitter-contract-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_emitter_contract_checker_parity.sh

self-host-backend-air-access-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_air_access_checker_parity.sh

self-host-backend-abi-layout-contract-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/backend_abi_layout_contract_checker_parity.sh

self-host-compatibility-evolution-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/compatibility_evolution_manifest_parity.sh

self-host-compatibility-corpus-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/compatibility_evolution_checker_parity.sh

self-host-mir-json-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_json_parity.sh

self-host-domain-topology-admission-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/domain/domain_topology_admission_owner.sh

self-host-dir-graph-inventory-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/dir_graph_inventory_owner.sh

self-host-intent-execution-plan-admission-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/intent/intent_execution_plan_json_admission_owner.sh

self-host-domain-runtime-assignment-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" \
		tests/self_hosted/parity/domain/domain_runtime_assignment_execution_owner.sh

self-host-domain-runtime-zone-sync-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" "$(BASH)" \
		tests/self_hosted/parity/domain/domain_runtime_zone_sync_execution_owner.sh

self-host-mir-cfg-graph-query-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_cfg_graph_query_owner_smoke.sh

self-host-mir-program-routine-index-owner-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_program_routine_index_owner_smoke.sh

self-host-json-bounded-string-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/json_bounded_string_owner_smoke.sh

self-host-codegen-type-env-preseal-epoch-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_NATIVE_LLVM_BIN="$(abspath $(PGY))" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/codegen/codegen_type_env_preseal_epoch_owner.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/type_env_state_retirement_owner.sh

self-host-expression-graph-identity-prefix-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/expression_graph_identity_prefix_owner_smoke.sh

self-host-routine-append-copy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_CC="$(CC)" "$(BASH)" tests/self_hosted/parity/mir/routine_append_copy_probe.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_CC="$(CC)" "$(BASH)" tests/self_hosted/parity/ownership/array_bool_storage_runtime_probe.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/routine_entry_exact_rebind_probe.sh

self-host-compiler-internal-caller-provenance-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/driver/compiler_internal_builtin_caller_provenance_owner.sh

self-host-mir-json-instruction-writer-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/mir_json_instruction_writer_byte_parity.sh

.PHONY: self-host-domain-topology-admission-test-smoke self-host-dir-graph-inventory-test-smoke self-host-intent-execution-plan-admission-test-smoke self-host-domain-runtime-assignment-test-smoke self-host-domain-runtime-zone-sync-test-smoke self-host-mir-cfg-graph-query-test-smoke self-host-mir-program-routine-index-owner-test-smoke self-host-json-bounded-string-test-smoke self-host-codegen-type-env-preseal-epoch-test-smoke self-host-expression-graph-identity-prefix-test-smoke self-host-routine-append-copy-test-smoke self-host-compiler-internal-caller-provenance-test-smoke self-host-mir-json-instruction-writer-parity-test-smoke

match-binding-type-fact-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/match_binding_type_fact_smoke.sh

mir-lower-stmt-render-fail-closed-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/mir_lower_stmt_render_fail_closed_smoke.sh

self-host-fuzz-backend-generator-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh

fuzz-backend-parity-test-smoke: $(PGY)
	PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh

fuzz-backend-parity-matrix-test-smoke: $(PGY)
	PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_FUZZ_COUNT=12 PGY_FUZZ_SEED=1 PGY_FUZZ_REFUSAL_BASELINE=tests/self_hosted/parity/frontend/fuzz_backend_parity_refusals.tsv PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh
	PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_FUZZ_COUNT=12 PGY_FUZZ_SEED=42 PGY_FUZZ_REFUSAL_BASELINE=tests/self_hosted/parity/frontend/fuzz_backend_parity_refusals.tsv PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh
	PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_FUZZ_COUNT=12 PGY_FUZZ_SEED=1001 PGY_FUZZ_REFUSAL_BASELINE=tests/self_hosted/parity/frontend/fuzz_backend_parity_refusals.tsv PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh

# Campaign variant: same oracle-on differential fuzz, but the seed and
# count come from the environment (defaults keep a bare `make` useful).
# CI passes PGY_FUZZ_SEED=$GITHUB_RUN_NUMBER so coverage rotates across
# runs instead of pinning to the three fixed matrix seeds -- the
# differential-fuzzing gap the docs/189 review flagged (the dual backend
# is a free oracle that was only ever run on a fixed corpus).
fuzz-backend-parity-campaign-test-smoke: $(PGY)
	PGY_FUZZ_BACKEND_RUN_ORACLE=1 PGY_FUZZ_COUNT="$${PGY_FUZZ_COUNT:-12}" PGY_FUZZ_SEED="$${PGY_FUZZ_SEED:-2026}" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/frontend/fuzz_backend_parity_generator_parity.sh

self-host-component-contract-test-smoke:
	"$(BASH)" tests/self_hosted/gates/self_hosted_component_contract_smoke.sh

self-host-hard-contract-test-smoke:
	"$(BASH)" tests/self_hosted/gates/self_host_hard_contract_smoke.sh

self-host-intent-observability-runtime-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_observability_installed_self_host_owner.sh

self-host-intent-observability-mir-identity-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_observability_mir_identity_owner.sh

.PHONY: self-host-intent-program-execution-test-smoke
self-host-intent-program-execution-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_program_execution_owner.sh

.PHONY: self-host-intent-program-mir-refusal-test-smoke
self-host-intent-program-mir-refusal-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_program_mir_refusal_owner.sh

self-host-progress-metric-test-smoke:
	"$(BASH)" tests/self_hosted/gates/self_host_progress_metric_smoke.sh

self-host-canonical-mir-verified-projection-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/mir/canonical_mir_verified_projection_owner.sh

self-host-canonical-mir-routine-phase-identity-test-smoke: self-host-canonical-mir-verified-projection-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/mir/canonical_mir_routine_phase_identity_owner.sh

self-host-generic-specialization-identity-epoch-test-smoke: self-host-canonical-mir-routine-phase-identity-test-smoke
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/generic_specialization_identity_epoch_owner.sh

self-host-public-mir-json-replacement-test-smoke: self-host-installed-driver-cli-mode-test-smoke self-host-generic-specialization-identity-epoch-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_mir_json_installed_self_host_owner.sh

self-host-public-mir-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_mir_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-return-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-return-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_return_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-logical-operand-json-diagnostic-receipt-test-smoke
self-host-public-logical-operand-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_logical_operand_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-condition-not-bool-json-diagnostic-receipt-test-smoke
self-host-public-condition-not-bool-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_condition_not_bool_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-not-operand-json-diagnostic-receipt-test-smoke
self-host-public-not-operand-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_not_operand_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-compare-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-compare-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_compare_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-binop-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-binop-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_binop_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-let-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-let-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_let_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-assign-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-assign-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_assign_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-call-arg-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-call-arg-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_call_arg_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-builtin-arg-type-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-builtin-arg-type-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_builtin_arg_type_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-value-param-collection-mutation-json-diagnostic-receipt-test-smoke
self-host-public-value-param-collection-mutation-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_value_param_collection_mutation_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-call-arity-mismatch-json-diagnostic-receipt-test-smoke
self-host-public-call-arity-mismatch-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_call_arity_mismatch_json_diagnostic_receipt_owner.sh

.PHONY: self-host-nested-collection-call-arity-semantic-admission-test-smoke
self-host-nested-collection-call-arity-semantic-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/nested_collection_call_arity_semantic_admission_owner.sh

.PHONY: self-host-vessel-method-argument-type-admission-test-smoke
self-host-vessel-method-argument-type-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/vessel_method_argument_type_admission_owner.sh

.PHONY: self-host-array-index-type-semantic-admission-test-smoke
self-host-array-index-type-semantic-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/array_index_type_semantic_admission_owner.sh

.PHONY: self-host-direct-mir-array-string-cleanup-test-smoke
self-host-direct-mir-array-string-cleanup-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/direct_mir_array_string_cleanup_fact_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/direct_mir_owned_bare_retired_return_lifetime_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/direct_mir_inout_member_restore_owner.sh

.PHONY: self-host-shared-storage-copy-landing-test-smoke
self-host-shared-storage-copy-landing-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/shared_storage_copy_landing_owner.sh

.PHONY: self-host-slice-copy-semantic-bridge-test-smoke
self-host-slice-copy-semantic-bridge-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/slice_copy_semantic_bridge_owner.sh

.PHONY: self-host-task-is-cancelled-builtin-test-smoke
self-host-task-is-cancelled-builtin-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/task_is_cancelled_builtin_owner.sh

.PHONY: effect-admission-test-smoke
effect-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/concept_semantics/effect_admission.sh

.PHONY: self-host-zone-spawn-transport-admission-test-smoke
self-host-zone-spawn-transport-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/zone_spawn_transport_admission_owner.sh

.PHONY: self-host-future-aggregate-storage-admission-test-smoke
self-host-future-aggregate-storage-admission-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/future_aggregate_storage_admission_owner.sh

.PHONY: aggregate-storage-transfer-test-smoke
aggregate-storage-transfer-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/ownership/aggregate_storage_transfer_smoke.sh

.PHONY: self-host-collection-descriptor-effect-test-smoke
self-host-collection-descriptor-effect-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_descriptor_effect_owner.sh

.PHONY: self-host-collection-map-payload-test-smoke
self-host-collection-map-payload-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_map_payload_owner.sh

.PHONY: self-host-collection-native-member-release-restore-test-smoke
self-host-collection-native-member-release-restore-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_native_member_release_restore_owner.sh

.PHONY: self-host-collection-replacement-cleanup-test-smoke
self-host-collection-replacement-cleanup-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_replacement_cleanup_owner.sh

.PHONY: self-host-rebound-string-array-test-smoke
self-host-rebound-string-array-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/rebound_string_array_owner.sh

.PHONY: self-host-direct-mir-scalar-result-bool-test-smoke
self-host-direct-mir-scalar-result-bool-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_result_bool_owner.sh

.PHONY: self-host-member-completed-read-test-smoke
self-host-member-completed-read-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/ownership/member_completed_read_owner.sh

.PHONY: self-host-public-parser-callable-contract-json-diagnostic-receipt-test-smoke
self-host-public-parser-callable-contract-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_parser_callable_contract_json_diagnostic_receipt_owner.sh

.PHONY: self-host-public-artifact-json-diagnostic-receipt-test-smoke
self-host-public-artifact-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_artifact_json_diagnostic_receipt_owner.sh

self-host-public-machine-manifest-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_machine_manifest_installed_self_host_owner.sh

self-host-public-tokens-replacement-test-smoke: self-host-public-machine-manifest-replacement-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_tokens_installed_self_host_owner.sh

.PHONY: self-host-public-tokens-json-diagnostic-receipt-test-smoke
self-host-public-tokens-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_tokens_json_diagnostic_receipt_owner.sh

self-host-public-ast-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_ast_installed_self_host_owner.sh

.PHONY: self-host-public-ast-json-diagnostic-receipt-test-smoke
self-host-public-ast-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_ast_json_diagnostic_receipt_owner.sh

self-host-public-capability-manifest-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_capability_manifest_installed_self_host_owner.sh

self-host-public-dir-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_dir_installed_self_host_owner.sh

self-host-source-inspection-opt-profile-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_source_inspection_opt_profile_owner.sh

self-host-mir-opt-profile-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_mir_opt_profile_owner.sh

self-host-llvm-ir-opt-profile-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_llvm_ir_opt_profile_owner.sh

.PHONY: self-host-public-llvm-ir-json-diagnostic-receipt-test-smoke
self-host-public-llvm-ir-json-diagnostic-receipt-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_llvm_ir_json_diagnostic_receipt_owner.sh

self-host-public-llvm-ir-replacement-test-smoke: self-host-public-mir-json-replacement-test-smoke self-host-llvm-ir-opt-profile-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_llvm_ir_installed_self_host_owner.sh

self-host-public-nested-scalar-cfg-llvm-test-smoke: self-host-public-llvm-ir-replacement-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_nested_scalar_cfg_llvm_owner.sh

self-host-public-llvm-ir-stdout-replacement-test-smoke: self-host-public-nested-scalar-cfg-llvm-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_llvm_ir_stdout_installed_self_host_owner.sh

self-host-live-replacement-test-smoke: self-host-public-llvm-ir-stdout-replacement-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" "$(BASH)" tests/self_hosted/gates/self_host_live_replacement_smoke.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_debug_installed_self_host_session_owner.sh

self-host-public-debug-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_debug_installed_self_host_session_owner.sh

self-host-installed-driver-cli-mode-test-smoke: self-host-public-machine-manifest-replacement-test-smoke self-host-source-inspection-opt-profile-test-smoke self-host-mir-opt-profile-test-smoke self-host-llvm-ir-opt-profile-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/installed_driver_cli_mode_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/codegen/binary_output_refusal_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_scalar_collection_phi_value_owner.sh
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_enum_payload_record_demand.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_input_read_failure_owner.sh

self-host-default-c-emit-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/default_c_emit_installed_self_host_owner.sh

self-host-default-c-compile-replacement-test-smoke: $(PGY) self-host-installed-driver-cli-mode-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/default_c_compile_installed_self_host_owner.sh

.PHONY: self-host-callable-parameter-identity-replacement-test-smoke
self-host-callable-parameter-identity-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_rung2_callable_parameter_identity_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/callable_parameter_installed_self_host_owner.sh

.PHONY: self-host-region-user-callee-replacement-test-smoke
self-host-region-user-callee-replacement-test-smoke: self-host-callable-parameter-identity-replacement-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/region_user_callee_installed_self_host_owner.sh

.PHONY: self-host-lowercase-entrypoint-replacement-test-smoke
self-host-lowercase-entrypoint-replacement-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/frontend/lowercase_entrypoint_installed_self_host_owner.sh

.PHONY: self-host-replacement-frontier-installed-test-smoke
self-host-replacement-frontier-installed-test-smoke: $(PGY)
	PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_rung2_callable_parameter_identity_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/callable_parameter_installed_self_host_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/region_user_callee_installed_self_host_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/frontend/lowercase_entrypoint_installed_self_host_owner.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_struct_argument_projection.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/domain/role_override_mir_replacement.sh

.PHONY: self-host-replacement-frontier-test-smoke
self-host-replacement-frontier-test-smoke: self-host-compiler
	$(MAKE) --no-print-directory self-host-replacement-frontier-installed-test-smoke

self-host-package-command-replacement-test-smoke: $(PGY) self-host-installed-driver-cli-mode-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/frontend/package_commands_installed_self_host_owner.sh

execution-lane-policy-test-smoke:
	"$(BASH)" tests/parallel/execution_lane_policy_smoke.sh

sea-execution-lane-golden-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/sea_execution_lane_golden_smoke.sh

lane-scheduler-test-smoke:
	"$(BASH)" tests/parallel/lane_scheduler_smoke.sh

self-host-execution-lane-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/self_host_execution_lane_parity_smoke.sh

memory-safety-failclosed-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/memory_safety_failclosed_smoke.sh

nested-array-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/nested_array_smoke.sh

checkedarith-failclosed-test-smoke:
	PLATFORM_CFLAGS="$(PLATFORM_CFLAGS)" THREAD_LINK_LIB="$(THREAD_LINK_LIB)" "$(BASH)" tests/runtime/checked_arith_failclosed_smoke.sh

generic-nested-failclosed-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/generic_nested_failclosed_smoke.sh

text-builder-owner-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/text_builder_diagnostic_isolation_smoke.sh
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/text_builder_owner_smoke.sh

parallel-disjoint-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_disjoint_split_smoke.sh

parallel-snapshot-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_snapshot_smoke.sh

parallel-capture-reach-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_capture_reach_smoke.sh

.PHONY: rocq-cost-git-context-test-smoke
rocq-cost-git-context-test-smoke:
	GIT_CONFIG_COUNT=2 GIT_CONFIG_KEY_0=safe.directory GIT_CONFIG_VALUE_0= \
		GIT_CONFIG_KEY_1=safe.directory GIT_CONFIG_VALUE_1="$(CURDIR)" \
		"$(BASH)" tests/proof/rocq_cost_receipt_git_context_smoke.sh

ability-coherence-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/ability_coherence_smoke.sh

parallel-vision-surface-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_vision_surface_smoke.sh

parallel-join-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/parallel/parallel_join_smoke.sh

duration-literal-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/duration_literal_smoke.sh

virtual-clock-test-smoke: $(PGY)
	CC="$(CC)" "$(BASH)" tests/runtime/virtual_clock_smoke.sh

stdlib-inventory-test-smoke:
	"$(BASH)" tests/repo/stdlib_inventory_smoke.sh

read-stdin-builtin-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/read_stdin_builtin_smoke.sh

# docs/151 Decision-0 empirical kernels: measured carriage verdicts per
# axis x mode (STATIC / RUNTIME / SILENT-COPY), locked on both backends.
axis-carriage-probe-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/axis_carriage_probe_smoke.sh

# docs/151 §8 falsification battery: constraint enforcement, unification/
# unbound diagnostics, default-arg binding, where x G-1 composition —
# measured voices locked on both backends.
generic-falsification-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/generic_falsification_smoke.sh

# A-15 pairwise axis-composition safety (docs/156): the 15-pair disposition
# matrix + the four reconciled docs/151 §4 edges stay registered, and the
# composition kernels' measured verdicts (cross-world transfer write-through
# finding; who-swap non-interference) are pinned on both backends.
axis-composition-test-smoke: $(PGY)
	@echo "=== Axis Composition Safety Matrix (docs/156, A-15) ==="
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/axis_composition_smoke.sh

secure-token-reuse-test-smoke:
	"$(BASH)" tests/security/secure_token_reuse_failclosed_smoke.sh

# Sandbox write path must refuse to follow a symlink out of PGY_IO_ROOT at
# open time (finding 2026-07-05-001, O_NOFOLLOW). POSIX-only; SKIPs cleanly on
# platforms without symlink semantics.
sandbox-symlink-nofollow-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/security/symlink_write_nofollow_smoke.sh

site-generator-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/repo/site_generator_smoke.sh

site: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" site/build.sh

self-host-compiler-world-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/gates/self_host_compiler_world_contract_smoke.sh

.PHONY: language-keyword-registry-test-smoke \
	callable-contract-vocabulary-test-smoke \
	mir-decl-field-kind-vocabulary-test-smoke \
	intent-observability-abi-registry-test-smoke \
	self-host-intent-callable-reachability-test-smoke \
	self-host-zone-authority-fact-test-smoke \
	self-host-intent-callable-execution-test-smoke \
	self-host-intent-outcome-frontend-test-smoke \
	self-host-intent-typed-outcome-execution-test-smoke \
	self-host-intent-typed-compensation-test-smoke \
	self-host-intent-guard-post-compensation-execution-test-smoke \
	self-host-intent-phase-carrier-negative-test-smoke \
	self-host-intent-execution-fact-contract-test-smoke \
	self-host-intent-zone-authority-transition-test-smoke \
	intent-typed-transition-native-execution-test-smoke \
	self-host-tobject-boundary-test-smoke \
	self-host-fallible-tobject-outcome-test-smoke \
	lsp-completion-registry-test-smoke \
	lsp-hover-registry-test-smoke \
	vscode-language-graph-test-smoke
language-keyword-registry-test-smoke:
	"$(BASH)" tests/registry/language_keyword_registry_smoke.sh

callable-contract-vocabulary-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/registry/callable_contract_vocabulary_smoke.sh

mir-decl-field-kind-vocabulary-test-smoke:
	"$(BASH)" tests/registry/mir_decl_field_kind_vocabulary_smoke.sh

intent-observability-abi-registry-test-smoke:
	"$(BASH)" tests/registry/intent_observability_abi_registry_smoke.sh

self-host-intent-callable-reachability-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_callable_reachability_owner.sh

self-host-zone-authority-fact-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/domain/zone_authority_fact_owner.sh

self-host-intent-callable-execution-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_callable_execution_owner.sh

self-host-intent-outcome-frontend-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_outcome_frontend_parser_owner.sh

self-host-intent-typed-outcome-execution-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_typed_outcome_execution_owner.sh

self-host-intent-typed-compensation-test-smoke: self-host-compiler
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_typed_outcome_compensation_owner.sh

self-host-intent-guard-post-compensation-execution-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" \
		PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_guard_post_compensation_execution_owner.sh

self-host-intent-phase-carrier-negative-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_phase_carrier_negative_owner.sh

self-host-intent-execution-fact-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_execution_fact_contract_owner.sh

self-host-intent-zone-authority-transition-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" \
		PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/intent/intent_zone_authority_transition_owner.sh

intent-typed-transition-native-execution-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/language/intent_typed_transition_native_execution_smoke.sh

self-host-tobject-boundary-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/domain/tobject_boundary_execution_owner.sh

self-host-fallible-tobject-outcome-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/driver/driver_rung2_fallible_tobject_outcome_owner.sh

lsp-completion-registry-test-smoke:
	"$(BASH)" tests/registry/lsp_completion_registry_smoke.sh

lsp-hover-registry-test-smoke: $(PGY) $(PGY_LSP)
	PGY_BIN="$(abspath $(PGY))" PGY_LSP_BIN="$(abspath $(PGY_LSP))" \
		"$(BASH)" tests/registry/lsp_hover_registry_smoke.sh

vscode-language-graph-test-smoke:
	"$(BASH)" tests/repo/vscode_language_graph_smoke.sh

debug-hygiene-test-smoke:
	"$(BASH)" tests/repo/debug_hygiene_smoke.sh

release-primary-debug-section-hygiene-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" \
		"$(BASH)" tests/backend/release_primary_debug_section_hygiene_smoke.sh

memory-string-safety-test-smoke:
	"$(BASH)" tests/ownership/memory_string_safety_smoke.sh

security-portability-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/semantic_termination_security_smoke.sh

llvm-campaign-projection-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/llvm_campaign_projection_smoke.sh

llvm-dnd-campaign-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/llvm_dnd_campaign_smoke.sh

beta-readiness-checklist-test-smoke:
	"$(BASH)" tests/repo/beta_readiness_checklist_smoke.sh

dogfood-webgl-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/repo/dogfood_webgl_smoke.sh

wasm-backend-parity-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/wasm_backend_parity_smoke.sh

formal-semantics-test-smoke: machine-layer-core-test-smoke machine-layer-pipeline-test-smoke
	"$(BASH)" tests/proof/formal_semantics_smoke.sh
	"$(BASH)" tests/proof/ir_minimality_adequacy_smoke.sh
	"$(BASH)" tests/proof/proof_carrying_adequacy_smoke.sh

machine-layer-core-test-smoke:
	"$(BASH)" tests/ir/machine_layer_core_smoke.sh

# Fresh bounded forest model, extracted update/teardown oracles and cost
# observations. This is not native allocator or whole-language evidence.
ownership-teardown-redteam-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/ownership_teardown_redteam_smoke.sh

.PHONY: ownership-teardown-redteam-test-smoke

# Focused fresh-kernel entrypoints. The full corpus already admits these
# permanent regression consumers; CI does not need another full-corpus loop.
async-reuse-redteam-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/parallel/async_reuse_redteam_smoke.sh

proof-redteam-lifecycle-authority-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/proof/proof_redteam_lifecycle_authority_smoke.sh

proof-redteam-main-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/proof/proof_redteam_main_smoke.sh

proof-reuse-identity-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/proof/proof_reuse_identity_smoke.sh

ownership-cutover-preflight-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/ownership_cutover_preflight_smoke.sh

.PHONY: async-reuse-redteam-test-smoke proof-redteam-lifecycle-authority-test-smoke \
        proof-redteam-main-test-smoke proof-reuse-identity-test-smoke \
        ownership-cutover-preflight-test-smoke

machine-layer-pipeline-test-smoke: $(PGY) machine-layer-manifest-test-smoke self-host-mir-machine-layer-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/machine_layer_pipeline_smoke.sh

air-drift-test-smoke:
	$(MAKE) test-air

air-json-schema-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/air_json_schema_smoke.sh

proof-carrying-pipeline-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/proof/proof_carrying_pipeline_smoke.sh

proof-carrying-adequacy-test-smoke: proof-carrying-pipeline-test-smoke
	"$(BASH)" tests/proof/proof_carrying_adequacy_smoke.sh

ownership-clean-model-test-smoke:
	"$(BASH)" tests/ownership/ownership_cleanup_smoke.sh

air-backend-nonimpact-test-smoke:
	$(MAKE) LLVM_ENABLED="$(LLVM_ENABLED)" $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_AIR_NONIMPACT_BACKENDS="$(AIR_NONIMPACT_BACKENDS)" \
	PGY_AIR_NONIMPACT_CASE_LIMIT="$(AIR_NONIMPACT_CASE_LIMIT)" \
	PGY_AIR_NONIMPACT_SHARD_COUNT="$(AIR_NONIMPACT_SHARD_COUNT)" \
	PGY_AIR_NONIMPACT_SHARD_INDEX="$(AIR_NONIMPACT_SHARD_INDEX)" \
	"$(BASH)" tests/ir/air_backend_nonimpact_smoke.sh

air-backend-nonimpact-full-test-smoke:
	$(MAKE) LLVM_ENABLED="$(LLVM_ENABLED)" $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	PGY_AIR_NONIMPACT_SOURCE=all \
	PGY_AIR_NONIMPACT_BACKENDS="$(AIR_NONIMPACT_BACKENDS)" \
	PGY_AIR_NONIMPACT_CASE_LIMIT="$(AIR_NONIMPACT_CASE_LIMIT)" \
	PGY_AIR_NONIMPACT_SHARD_COUNT="$(AIR_NONIMPACT_SHARD_COUNT)" \
	PGY_AIR_NONIMPACT_SHARD_INDEX="$(AIR_NONIMPACT_SHARD_INDEX)" \
	"$(BASH)" tests/ir/air_backend_nonimpact_smoke.sh

codegen-determinism-test-smoke:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/backend/codegen_determinism_smoke.sh

runtime-none-contract-test-smoke:
	PGY_BIN="$(abspath $(PGY))" \
	PGY_RUNTIME_NONE_ALLOW_MISSING_BIN=1 \
	"$(BASH)" tests/runtime/runtime_none_contract_smoke.sh

raw-escape-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" \
	"$(BASH)" tests/ownership/raw_escape_contract_smoke.sh

# Reads shell scripts only, so it needs no compiler and stays cheap enough to
# run beside the other contract gates.
gate-subject-declaration-test-smoke:
	"$(BASH)" tests/repo/gate_subject_declaration_smoke.sh

gate-script-reachability-test-smoke:
	python3 tests/repo/gate_script_reachability_smoke.py

semantic-inc-size-test-smoke:
	"$(BASH)" tests/repo/semantic_inc_size_smoke.sh

semantic-tu-size-test-smoke:
	"$(BASH)" tests/repo/semantic_tu_size_smoke.sh

production-header-size-test-smoke: $(PGY)
	python3 tests/repo/source_size_count_test.py
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_CC="$(CC)" "$(BASH)" tests/self_hosted/parity/driver/source_size_c_owner_probe.sh
	"$(BASH)" tests/repo/production_header_size_smoke.sh
	"$(BASH)" tests/self_hosted/parity/driver/production_header_size_checker_parity.sh

# Pergyra-side primary gate: no C-side smoke owns the .c file cap today.
production-c-size-test-smoke: $(PGY)
	python3 tests/repo/source_size_count_test.py
	PGY_BIN="$(abspath $(PGY))" PGY_SELFHOST_CC="$(CC)" "$(BASH)" tests/self_hosted/parity/driver/source_size_c_owner_probe.sh
	"$(BASH)" tests/self_hosted/parity/driver/production_c_size_checker_parity.sh

# Pergyra-side primary gate: examples/ inventory has no C-side smoke today.
examples-inventory-test-smoke: $(PGY)
	"$(BASH)" tests/self_hosted/parity/frontend/examples_inventory_checker_parity.sh

backend-inc-size-test-smoke:
	"$(BASH)" tests/repo/backend_inc_size_smoke.sh

test-inc-size-test-smoke:
	"$(BASH)" tests/repo/test_inc_size_smoke.sh

transpile-strict-source-test-smoke:
	"$(BASH)" tests/backend/transpile_strict_source_smoke.sh

source-test-harness-compile-test-smoke:
	PLATFORM_CFLAGS="$(PLATFORM_CFLAGS)" "$(BASH)" tests/self_hosted/gates/source_test_harness_compile_smoke.sh

inc-sentinel-test-smoke:
	"$(BASH)" tests/backend/inc_sentinel_smoke.sh

semantic-core-shape-test-smoke:
	"$(BASH)" tests/ir/semantic_core_shape_smoke.sh

type-resolution-dag-test-smoke: $(SEMANTIC_TEST)
	SEMANTIC_TEST_BIN="$(abspath $(SEMANTIC_TEST))" "$(BASH)" tests/ir/type_resolution_dag_smoke.sh

semantic-fixture-isolation-test-smoke: $(SEMANTIC_TEST)
	SEMANTIC_TEST_BIN="$(abspath $(SEMANTIC_TEST))" "$(BASH)" tests/ir/semantic_fixture_isolation_smoke.sh

diagnostic-registry-test-smoke:
	"$(BASH)" tests/registry/diagnostic_registry_smoke.sh

layered-diagnostics-contract-test-smoke:
	"$(BASH)" tests/language/layered_diagnostics_contract_smoke.sh

runtime-panic-abi-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/runtime_panic_abi_smoke.sh

runtime-panic-codegen-test-smoke: $(PGY)
	PGY_RUNTIME_PANIC_CODEGEN_BACKENDS="$${PGY_RUNTIME_PANIC_CODEGEN_BACKENDS:-$(RUNTIME_PANIC_CODEGEN_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/runtime_panic_codegen_smoke.sh

slot-contract-test-smoke: $(PGY)
	PGY_SLOT_CONTRACT_BACKENDS="$${PGY_SLOT_CONTRACT_BACKENDS:-$(SLOT_CONTRACT_BACKENDS)}" \
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/slot_contract_smoke.sh

hashmap-owned-string-provenance-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/hashmap_owned_string_provenance_smoke.sh

.PHONY: native-unsafe-negative-refusal-test-smoke
native-unsafe-negative-refusal-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/native_unsafe_negative_refusal_smoke.sh

.PHONY: foreach-string-borrow-refusal-test-smoke
foreach-string-borrow-refusal-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/foreach_string_borrow_refusal_smoke.sh
.PHONY: inout-call-string-loan-refusal-test-smoke
inout-call-string-loan-refusal-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/inout_call_string_loan_refusal_smoke.sh

.PHONY: unknown-string-store-copy-test-smoke
unknown-string-store-copy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/unknown_string_store_copy_smoke.sh

.PHONY: owned-string-result-borrowed-payload-test-smoke
owned-string-result-borrowed-payload-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/owned_string_result_borrowed_payload_smoke.sh

.PHONY: inout-formal-element-store-copy-test-smoke
inout-formal-element-store-copy-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/inout_formal_element_store_copy_smoke.sh

.PHONY: process-args-utf8-test-smoke
process-args-utf8-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/process_args_utf8_smoke.sh

.PHONY: hashmap-string-storage-runtime-test-smoke hashmap-i32-storage-runtime-test-smoke hashmap-i64-storage-runtime-test-smoke hashmap-bool-storage-runtime-test-smoke hashmap-key-storage-runtime-test-smoke hashmap-admission-test-smoke
hashmap-string-storage-runtime-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/hashmap_string_storage_runtime_smoke.sh

hashmap-i32-storage-runtime-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/hashmap_i32_storage_runtime_smoke.sh

hashmap-i64-storage-runtime-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/hashmap_i64_storage_runtime_smoke.sh

hashmap-bool-storage-runtime-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/hashmap_bool_storage_runtime_smoke.sh

hashmap-key-storage-runtime-test-smoke: \
		hashmap-string-storage-runtime-test-smoke \
		hashmap-i32-storage-runtime-test-smoke \
		hashmap-i64-storage-runtime-test-smoke \
		hashmap-bool-storage-runtime-test-smoke

hashmap-admission-test-smoke: $(PGY) self-host-compiler
	PGY_BIN="$(abspath $(PGY))" \
	PGY_SELFHOST_PREBUILT_DRIVER="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/concept_semantics/hashmap_admission.sh

.PHONY: collection-ownership-fact-projection-test-smoke
collection-ownership-fact-projection-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/collection_ownership_fact_projection_smoke.sh

.PHONY: long-literal-exactness-test-smoke
long-literal-exactness-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/long_literal_exactness_smoke.sh

.PHONY: call-argument-evaluation-order-test-smoke
call-argument-evaluation-order-test-smoke: $(PGY) array-member-mutation-test-smoke
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/call_argument_evaluation_order_smoke.sh

.PHONY: self-host-public-array-drop-test-smoke
self-host-public-array-drop-test-smoke: self-host-compiler
	"$(BASH)" tests/self_hosted/parity/codegen/linked_runtime_compile_profile_smoke.sh
	"$(BASH)" tests/self_hosted/parity/public_route/public_array_drop_owner_smoke.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/public_route/public_array_drop.sh

.PHONY: self-host-array-string-layout-consumer-closure-test-smoke
self-host-array-string-layout-consumer-closure-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/array_string_layout_consumer_closure_owner.sh

.PHONY: self-host-array-index-receiver-admission-test-smoke
self-host-direct-mir-scalar-graph-plan-test-smoke: self-host-array-index-receiver-admission-test-smoke
self-host-array-index-receiver-admission-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/one_mir/one_mir_string_array_mutation_projection.sh
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/array_mutation_receiver_use_contract.sh

.PHONY: self-host-collection-ownership-semantic-test-smoke
# One build per backend of every contract probe that imports the self-host
# semantic body owner (docs/truth/decisions/2026-11-11_semantic_owner_probes_merge_into_one_build.md).
# Gates admit it only through the receipts in SEMANTIC_OWNER_PROBE_DIR.
SEMANTIC_OWNER_PROBE_DIR := $(abspath .tmp/self_hosted/semantic_owner_probe)
SEMANTIC_OWNER_PROBE_BUILD_SECONDS ?= 1200
.PHONY: self-host-semantic-owner-probe-build
self-host-semantic-owner-probe-build: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/semantic_owner_probe_build.sh \
		"$(SEMANTIC_OWNER_PROBE_DIR)" $(SEMANTIC_OWNER_PROBE_BUILD_SECONDS)

# The identity cell receiver probe is one program of the shared build above.
.PHONY: self-host-identity-cell-receiver-test-smoke
self-host-identity-cell-receiver-test-smoke: $(PGY) self-host-compiler self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" \
		python3 tests/concept_semantics/identity_cell_receiver_execution.py \
		"$(abspath $(PGY))" "$(abspath $(SELF_HOST_DRIVER))"

# Forged native MIR against the owned-collection flow, through two modes of
# the identity program above. Admission only; push CI runs it in the self-host shard.
.PHONY: self-host-direct-mir-owned-collection-execution-test-smoke
self-host-direct-mir-owned-collection-execution-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" \
		"$(BASH)" tests/self_hosted/parity/direct_mir/direct_mir_owned_collection_execution_owner.sh

self-host-collection-ownership-semantic-test-smoke: collection-ownership-fact-projection-test-smoke self-host-collection-ownership-fact-carrier-test-smoke self-host-call-handoff-row-reader-test-smoke hashmap-key-storage-runtime-test-smoke hashmap-admission-test-smoke self-host-public-array-drop-test-smoke self-host-nominal-constructor-field-identity-test-smoke self-host-collection-inout-effect-test-smoke self-host-collection-owned-result-test-smoke self-host-collection-member-identity-test-smoke self-host-collection-aggregate-entry-requirement-test-smoke self-host-collection-aggregate-release-source-test-smoke self-host-collection-constructor-field-input-test-smoke collection-native-storage-escape-test-smoke
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_ownership_semantic_owner.sh

.PHONY: self-host-nominal-constructor-field-identity-test-smoke
self-host-nominal-constructor-field-identity-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/semantic/nominal_constructor_field_identity_owner.sh

.PHONY: self-host-collection-inout-effect-test-smoke
.PHONY: collection-native-storage-escape-test-smoke
collection-native-storage-escape-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_native_storage_escape_owner.sh

.PHONY: self-host-semantic-query-reuse-test-smoke
self-host-semantic-query-reuse-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/semantic_query_reuse_owner.sh

.PHONY: self-host-dir-intent-source-receipt-test-smoke
self-host-dir-intent-source-receipt-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/mir/dir_intent_source_receipt_owner.sh

.PHONY: self-host-collection-formal-key-consumption-test-smoke
self-host-collection-formal-key-consumption-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_formal_key_consumption_owner.sh

.PHONY: self-host-formal-element-copy-stage1-test-smoke
self-host-formal-element-copy-stage1-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/formal_element_copy_stage1_owner.sh

.PHONY: self-host-formal-element-copy-stage2-test-smoke
self-host-formal-element-copy-stage2-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/formal_element_copy_stage2_owner.sh

.PHONY: self-host-collection-binding-move-prefix-test-smoke
self-host-collection-binding-move-prefix-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_binding_move_prefix_owner.sh

.PHONY: self-host-collection-member-permission-test-smoke
self-host-collection-member-permission-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/member_indexed_read_permission.sh

.PHONY: self-host-collection-field-read-summary-test-smoke
self-host-collection-field-read-summary-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_field_read_summary_owner.sh

.PHONY: self-host-collection-focus-recovery-test-smoke
self-host-collection-focus-recovery-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_focus_recovery_owner.sh

self-host-collection-inout-effect-test-smoke: builtin-argument-retention-registry-test-smoke self-host-collection-formal-key-consumption-test-smoke self-host-formal-element-copy-stage1-test-smoke self-host-formal-element-copy-stage2-test-smoke self-host-collection-binding-move-prefix-test-smoke self-host-collection-member-permission-test-smoke self-host-collection-focus-recovery-test-smoke $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_inout_effect_owner.sh

.PHONY: self-host-collection-owned-result-test-smoke
self-host-collection-owned-result-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_owned_result_owner.sh

.PHONY: self-host-collection-constructor-field-input-test-smoke
self-host-collection-constructor-field-input-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_constructor_field_input_owner.sh

.PHONY: self-host-collection-member-identity-test-smoke
self-host-collection-member-identity-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_member_identity_owner.sh

.PHONY: self-host-collection-aggregate-entry-requirement-test-smoke
self-host-collection-aggregate-entry-requirement-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_aggregate_entry_requirement_owner.sh

.PHONY: self-host-collection-aggregate-release-source-test-smoke
self-host-collection-aggregate-release-source-test-smoke: $(PGY) self-host-semantic-owner-probe-build
	PGY_SEMANTIC_OWNER_PROBE_DIR="$(SEMANTIC_OWNER_PROBE_DIR)" PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/ownership/collection_aggregate_release_source_owner.sh

.PHONY: self-host-enum-qualified-environment-test-smoke
self-host-enum-qualified-environment-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/self_hosted/parity/semantic/enum_qualified_environment_fact_owner.sh

.PHONY: self-host-mir-round-trip-semantic-test-smoke
self-host-mir-round-trip-semantic-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/mir/mir_round_trip_semantic_owner.sh

.PHONY: self-host-collection-ownership-fact-carrier-test-smoke
self-host-collection-ownership-fact-carrier-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/collection_ownership_fact_carrier_owner.sh

# Call hand-off rows (slice S2): both producers' rows pass the installed
# driver's MIR admission, and forged rows the rule cannot produce are refused.
.PHONY: self-host-call-handoff-row-reader-test-smoke
self-host-call-handoff-row-reader-test-smoke: self-host-compiler
	PGY_BIN="$(abspath $(PGY))" PGY_SELF_DRIVER_BIN="$(abspath $(SELF_HOST_DRIVER))" \
		"$(BASH)" tests/self_hosted/parity/ownership/call_handoff_row_reader_owner.sh

mir-param-carriage-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ir/mir_param_carriage_smoke.sh

runtime-frontier-contract-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/runtime_frontier_contract_smoke.sh

runtime-frontier-policy-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/runtime_frontier_policy_smoke.sh

# Direct current-source probes, independent of cached runtime objects.
runtime-proof-redteam-test-smoke:
	CC="$(CC)" "$(BASH)" tests/runtime/runtime_intent_identity_reuse_smoke.sh
	CC="$(CC)" "$(BASH)" tests/runtime/runtime_host_clock_smoke.sh
	CC="$(CC)" "$(BASH)" tests/runtime/runtime_c_profile_smoke.sh

runtime-now-compiler-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/runtime/runtime_now_compiler_smoke.sh

call-scalar-widening-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/call_scalar_widening_smoke.sh

.PHONY: runtime-proof-redteam-test-smoke runtime-now-compiler-test-smoke call-scalar-widening-test-smoke

parser-lexer-diagnostic-test-smoke:
	"$(BASH)" tests/language/parser_lexer_diagnostic_smoke.sh

parser-imported-intent-composition-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/parser_imported_intent_composition_smoke.sh

diagnostics-json-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/language/diagnostics_json_smoke.sh

backend-compare-inventory-test-smoke:
	PGY_BACKEND_COMPARE_INVENTORY_ONLY=1 "$(BASH)" tests/backend/compare_backends.sh

PGY_BACKEND_COMPARE_COMPILER_MODE ?= build

llvm-test-backend-compare: $(if $(filter 0,$(PGY_BACKEND_COMPARE_PRECHECK)),,$(ABI_PIPELINE_TEST))
	$(MAKE) backend-compare-inventory-test-smoke
	@case "$(PGY_BACKEND_COMPARE_COMPILER_MODE)" in \
		build) $(MAKE) LLVM_ENABLED=1 $(PGY) ;; \
		prebuilt) \
			test -x "$(PGY)" || { echo "backend-compare: prebuilt compiler is missing: $(PGY)" >&2; exit 2; }; \
			test -x "$(SELF_HOST_DRIVER)" || { echo "backend-compare: prebuilt self-host driver is missing: $(SELF_HOST_DRIVER)" >&2; exit 2; } ;; \
		*) echo "backend-compare: unknown compiler mode: $(PGY_BACKEND_COMPARE_COMPILER_MODE)" >&2; exit 2 ;; \
	esac
	PGY_BIN="$(abspath $(PGY))" \
	PGY_CC="$(CC)" \
	PGY_ABI_PIPELINE_TEST_BIN="$(abspath $(ABI_PIPELINE_TEST))" \
	LLVM_INSTALL="$(LLVM_INSTALL)" \
	PGY_BACKEND_COMPARE_PRECHECK_SAME_PROCESS="$(PGY_BACKEND_COMPARE_PRECHECK)" \
	PGY_BACKEND_COMPARE_JOBS="$(PGY_BACKEND_COMPARE_JOBS)" \
	PGY_BACKEND_COMPARE_SHARD_TOTAL="$(PGY_BACKEND_COMPARE_SHARD_TOTAL)" \
	PGY_BACKEND_COMPARE_SHARD_INDEX="$(PGY_BACKEND_COMPARE_SHARD_INDEX)" \
	PGY_BACKEND_COMPARE_CASES="$(PGY_BACKEND_COMPARE_CASES)" \
	PGY_BACKEND_COMPARE_START_INDEX="$(PGY_BACKEND_COMPARE_START_INDEX)" \
	PGY_BACKEND_COMPARE_MAX_CASES="$(PGY_BACKEND_COMPARE_MAX_CASES)" \
	"$(BASH)" tests/backend/compare_backends.sh

air-strict-backend-compare-test-smoke: $(if $(filter 0,$(PGY_BACKEND_COMPARE_PRECHECK)),,$(ABI_PIPELINE_TEST))
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	PGY_AIR_STRICT_EVIDENCE=1 \
	PGY_BIN="$(abspath $(PGY))" \
	PGY_CC="$(CC)" \
	PGY_ABI_PIPELINE_TEST_BIN="$(abspath $(ABI_PIPELINE_TEST))" \
	LLVM_INSTALL="$(LLVM_INSTALL)" \
	PGY_BACKEND_COMPARE_PRECHECK_SAME_PROCESS="$(PGY_BACKEND_COMPARE_PRECHECK)" \
	PGY_BACKEND_COMPARE_JOBS="$(PGY_BACKEND_COMPARE_JOBS)" \
	PGY_BACKEND_COMPARE_SHARD_TOTAL="$(PGY_BACKEND_COMPARE_SHARD_TOTAL)" \
	PGY_BACKEND_COMPARE_SHARD_INDEX="$(PGY_BACKEND_COMPARE_SHARD_INDEX)" \
	PGY_BACKEND_COMPARE_CASES="$(PGY_BACKEND_COMPARE_CASES)" \
	PGY_BACKEND_COMPARE_START_INDEX="$(PGY_BACKEND_COMPARE_START_INDEX)" \
	PGY_BACKEND_COMPARE_MAX_CASES="$(PGY_BACKEND_COMPARE_MAX_CASES)" \
	"$(BASH)" tests/backend/compare_backends.sh

example-test-smoke:
	$(MAKE) $(PGY)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/repo/example_contract_smoke.sh

string-window-builtins-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/string_window_builtins_smoke.sh

# Native and installed self-host routes give the same extent verdicts.
string-window-extent-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" "$(BASH)" tests/ownership/string_window_extent_smoke.sh

llvm-test-all:
	$(MAKE) LLVM_ENABLED=1 test
	$(MAKE) LLVM_ENABLED=1 test-parser
	$(MAKE) LLVM_ENABLED=1 test-semantic
	$(MAKE) LLVM_ENABLED=1 test-transpile
	$(MAKE) LLVM_ENABLED=1 test-memory
	$(MAKE) LLVM_ENABLED=1 test-concurrency
	$(MAKE) LLVM_ENABLED=1 test-hir
	$(MAKE) LLVM_ENABLED=1 $(PGY) $(ABI_PIPELINE_TEST)
	PGY_BIN="$(abspath $(PGY))" PGY_CC="$(CC)" "$(BASH)" tests/backend/llvm_smoke.sh
	PGY_BIN="$(abspath $(PGY))" \
	PGY_CC="$(CC)" \
	PGY_ABI_PIPELINE_TEST_BIN="$(abspath $(ABI_PIPELINE_TEST))" \
	PGY_BACKEND_COMPARE_PRECHECK_SAME_PROCESS=1 \
	"$(BASH)" tests/backend/compare_backends.sh

check-linux-toolchain:
	@cc_machine="$$( $(CI_LINUX_CC) -dumpmachine 2>/dev/null || true )"; \
	if echo "$$cc_machine" | grep -qi 'mingw'; then \
		echo "ci-linux requires a native Linux toolchain." >&2; \
		echo "current CC: $(CI_LINUX_CC)" >&2; \
		echo "detected target: $${cc_machine:-unknown}" >&2; \
		exit 1; \
	fi

check-macos-toolchain:
	@cc_machine="$$( $(CI_MACOS_CC) -dumpmachine 2>/dev/null || true )"; \
	if echo "$$cc_machine" | grep -qi 'darwin'; then \
		exit 0; \
	fi; \
	echo "ci-macos requires a native macOS/Darwin toolchain." >&2; \
	echo "current CC: $(CI_MACOS_CC)" >&2; \
	echo "detected target: $${cc_machine:-unknown}" >&2; \
	echo "hint: run under GitHub Actions macos-latest or a native macOS shell." >&2; \
	exit 1

check-build-tools:
	@if ! "$(BASH)" -lc 'exit 0' >/dev/null 2>&1; then \
		echo "build preflight requires bash for smoke tests and CI scripts." >&2; \
		echo "current BASH: $(BASH)" >&2; \
		echo "hint: install bash, or run from MSYS2/Git Bash/WSL on Windows." >&2; \
		exit 1; \
	fi
	@if ! $(CC) --version >/dev/null 2>&1; then \
		echo "build preflight requires a working C compiler." >&2; \
		echo "current CC: $(CC)" >&2; \
		echo "hint: install gcc/clang, or set CC=/path/to/compiler." >&2; \
		exit 1; \
	fi
	@if [ "$(LLVM_ENABLED)" != "0" ]; then \
		if [ -n "$(LLVM_CONFIG)" ] && "$(LLVM_CONFIG)" --version >/dev/null 2>&1; then \
			exit 0; \
		fi; \
		if [ -n "$(LLVM_MONOLITHIC_SONAME)" ] && [ -f "$(LLVM_MONOLITHIC_SONAME)" ]; then \
			exit 0; \
		fi; \
		if [ -f "$(LLVM_DIR)/llvm-c/Core.h" ] && [ -d "$(LLVM_INSTALL)/lib" ]; then \
			exit 0; \
		fi; \
		echo "build preflight requires LLVM when LLVM_ENABLED=$(LLVM_ENABLED)." >&2; \
		echo "hint: install llvm-config/libLLVM, or run with LLVM_ENABLED=0 for the C backend." >&2; \
		exit 1; \
	fi
	@if [ "$(ENABLE_ASM_FASTPATH)" != "1" ]; then \
		echo "build preflight: assembly runtime objects are disabled by default; set ENABLE_ASM_FASTPATH=1 to opt in." >&2; \
	elif [ -z "$(NASM)" ]; then \
		echo "build preflight: nasm not found; assembly runtime objects are disabled." >&2; \
	fi

SECURITY_OPENSSL_PREFLIGHT = tests/security/security_openssl_preflight.c
SECURITY_WINDOWS_PREFLIGHT = tests/security/security_windows_bcrypt_preflight.c

check-security-toolchain: | $(BUILD_DIR)
ifeq ($(EXEEXT),.exe)
	@echo "security test preflight: checking Windows CNG/BCrypt provider"
	$(CC) $(PLATFORM_CFLAGS) $(SECURITY_WINDOWS_PREFLIGHT) -o $(BUILD_DIR)/pgy_bcrypt_check$(EXEEXT) -lbcrypt
	@$(BASH) -c "rm -f '$(BUILD_DIR)/pgy_bcrypt_check$(EXEEXT)'"
else
	@echo "security test preflight: checking OpenSSL EVP/HMAC/RAND provider"
	$(CC) $(PLATFORM_CFLAGS) $(SECURITY_OPENSSL_PREFLIGHT) -o $(BUILD_DIR)/pgy_openssl_check$(EXEEXT) -lssl -lcrypto
	@$(BASH) -c "rm -f '$(BUILD_DIR)/pgy_openssl_check$(EXEEXT)'"
endif

ci-linux:
	@CI_LINUX_CC="$(CI_LINUX_CC)" \
	 CI_LINUX_BUILD_DIR="$(CI_LINUX_BUILD_DIR)" \
	 CI_LINUX_BIN_DIR="$(CI_LINUX_BIN_DIR)" \
	 CI_BACKEND_COMPARE_SHARD_TOTAL="$(CI_BACKEND_COMPARE_SHARD_TOTAL)" \
	 CI_BACKEND_COMPARE_SHARD_INDEX="$(CI_BACKEND_COMPARE_SHARD_INDEX)" \
	 PGY_CI_NAME=ci-linux \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_linux_steps.sh

ci-push-linux:
	@CI_LINUX_CC="$(CI_LINUX_CC)" \
	 CI_LINUX_BUILD_DIR="$(CI_LINUX_BUILD_DIR)" \
	 CI_LINUX_BIN_DIR="$(CI_LINUX_BIN_DIR)" \
	 PGY_CI_NAME=ci-push-linux \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_push_linux_steps.sh

ci-macos:
	@CI_MACOS_CC="$(CI_MACOS_CC)" \
	 CI_MACOS_BUILD_DIR="$(CI_MACOS_BUILD_DIR)" \
	 CI_MACOS_BIN_DIR="$(CI_MACOS_BIN_DIR)" \
	 PGY_CI_NAME=ci-macos \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_macos_steps.sh

ci-push-macos:
	@CI_MACOS_CC="$(CI_MACOS_CC)" \
	 CI_MACOS_BUILD_DIR="$(CI_MACOS_BUILD_DIR)" \
	 CI_MACOS_BIN_DIR="$(CI_MACOS_BIN_DIR)" \
	 PGY_CI_NAME=ci-push-macos \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_push_macos_steps.sh

check-windows-toolchain:
	@cc_machine="$$( $(CI_WINDOWS_CC) -dumpmachine 2>/dev/null || true )"; \
	if [ -n "$(MSYSTEM)" ] && [ "$(PGY_WINDOWS_BASH_IS_MSYS)" != "1" ]; then \
		echo "ci-windows requires MSYS2 bash when MSYSTEM is set." >&2; \
		echo "selected bash: $(BASH)" >&2; \
		echo "hint: run from an MSYS2 shell, not Git Bash with a synthetic MSYSTEM." >&2; \
		exit 1; \
	fi; \
	if [ -n "$(PGY_WINDOWS_BASH)" ] && [ "$(PGY_WINDOWS_BASH_IS_MSYS)" != "1" ] && echo "$$cc_machine" | grep -qi 'mingw'; then \
		echo "ci-windows requires MSYS2 bash for Windows-hosted MinGW builds." >&2; \
		echo "selected bash: $(BASH)" >&2; \
		echo "hint: install/run from MSYS2, or run ci-windows as a cross build from a POSIX host." >&2; \
		exit 1; \
	fi; \
	if [ -n "$${MSYSTEM:-}" ] || echo "$$cc_machine" | grep -qi 'mingw'; then \
		exit 0; \
	fi; \
	echo "ci-windows requires an MSYS2/MinGW toolchain." >&2; \
	echo "current CC: $(CI_WINDOWS_CC)" >&2; \
	echo "detected target: $${cc_machine:-unknown}" >&2; \
	echo "hint: run under GitHub Actions windows-latest with msys2/setup-msys2," >&2; \
	echo "      or use a MinGW cross-compiler such as x86_64-w64-mingw32-gcc." >&2; \
	exit 1

ci-windows:
	@CI_WINDOWS_CC="$(CI_WINDOWS_CC)" \
	 CI_WINDOWS_BUILD_DIR="$(CI_WINDOWS_BUILD_DIR)" \
	 CI_WINDOWS_BIN_DIR="$(CI_WINDOWS_BIN_DIR)" \
	 CI_WINDOWS_RUNNABLE="$(CI_WINDOWS_RUNNABLE)" \
	 CI_WINDOWS_CC_MACHINE="$(CI_WINDOWS_CC_MACHINE)" \
	 WINDOWS_LLVM_READY="$(WINDOWS_LLVM_READY)" \
	 CI_BACKEND_COMPARE_SHARD_TOTAL="$(CI_BACKEND_COMPARE_SHARD_TOTAL)" \
	 CI_BACKEND_COMPARE_SHARD_INDEX="$(CI_BACKEND_COMPARE_SHARD_INDEX)" \
	 PGY_CI_NAME=ci-windows \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_windows_steps.sh

ci-push-windows:
	@CI_WINDOWS_CC="$(CI_WINDOWS_CC)" \
	 CI_WINDOWS_BUILD_DIR="$(CI_WINDOWS_BUILD_DIR)" \
	 CI_WINDOWS_BIN_DIR="$(CI_WINDOWS_BIN_DIR)" \
	 CI_WINDOWS_RUNNABLE="$(CI_WINDOWS_RUNNABLE)" \
	 CI_WINDOWS_CC_MACHINE="$(CI_WINDOWS_CC_MACHINE)" \
	 PGY_CI_NAME=ci-push-windows \
	 "$(BASH)" scripts/ci_step_runner.sh scripts/ci_push_windows_steps.sh

# -----------------------------------------------------------------
# pgy driver convenience targets
# -----------------------------------------------------------------
example-hello: $(PGY)
	"$(PGY)" examples/hello.pgy --run -v

example-slots: $(PGY)
	"$(PGY)" examples/slots.pgy --run -v

# Emit C only
emit-c-%: $(PGY)
	"$(PGY)" examples/$*.pgy --emit-c -v

# Emit LLVM IR only
emit-llvm-%:
	$(MAKE) LLVM_ENABLED=1 $(PGY)
	"$(PGY)" examples/$*.pgy --emit-llvm -o $*.ll -v

# -----------------------------------------------------------------
# Maintenance
# -----------------------------------------------------------------
clean:
	"$(BASH)" -c "rm -rf '$(BUILD_DIR)' '$(BIN_DIR)'"

clean-objects:
	$(pgy_clean_build_artifacts)

clean-scratch:
	"$(BASH)" -c "rm -rf '$(PROJECT_ROOT)'/.tmp"

build-resource-report:
	"$(BASH)" scripts/build_resource_report.sh "$(PROJECT_ROOT)"

PGY_BUILD_PRESSURE_LIMIT_MB ?= 3072
build-pressure-dev-compiler:
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass -File scripts/measure_build_pressure.ps1 -Label dev-compiler -Command "$(MAKE)" -Arguments dev-compiler -LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit; \
	else \
		echo "[build-pressure] powershell not found; use scripts/measure_build_pressure.ps1 on Windows"; \
	fi

build-pressure-compiler:
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass -File scripts/measure_build_pressure.ps1 -Label compiler -Command "$(MAKE)" -Arguments compiler -LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit; \
	else \
		echo "[build-pressure] powershell not found; use scripts/measure_build_pressure.ps1 on Windows"; \
	fi

build-pressure-self-host-compiler:
	@if command -v powershell >/dev/null 2>&1; then \
		powershell -NoProfile -ExecutionPolicy Bypass -File scripts/measure_build_pressure.ps1 -Label self-host-compiler -Command "$(MAKE)" -Arguments self-host-compiler -LimitMB $(PGY_BUILD_PRESSURE_LIMIT_MB) -StopOnLimit; \
	else \
		echo "[build-pressure] powershell not found; use scripts/measure_build_pressure.ps1 on Windows"; \
	fi

clean-local-variant-artifacts:
	"$(BASH)" -c 'set -eu; find "$(PROJECT_ROOT)" -maxdepth 1 -type d \( -name "build-*" -o -name "bin-*" \) -prune -exec rm -rf -- {} +'

clean-local-artifacts: clean clean-scratch clean-local-variant-artifacts

# Force a default compiler/LSP rebuild from scratch. Use when source edits
# aren't reflected (stale .o, broken .d, CONFIG_STAMP mismatch, etc).
# See docs/tooling/91_build_troubleshooting.md.
rebuild: clean
	$(MAKE) all

debug: CFLAGS += -DDEBUG -g3 -O0
debug: $(PGY)

release: CFLAGS += -DNDEBUG -O3 -flto
release: $(PGY) $(PGY_LSP) self-host-compiler self-host-lsp

analyze:
	cppcheck --enable=all --suppress=missingIncludeSystem $(SRC_DIR)

format:
	find $(SRC_DIR) -name "*.c" -o -name "*.h" | xargs clang-format -i

memcheck: debug
	valgrind --leak-check=full --show-leak-kinds=all ./$(TRANSPILE_TEST)

lsp: $(PGY_LSP) self-host-lsp

.PHONY: ownership-gc-comparison-test-smoke
ownership-gc-comparison-test-smoke:
	"$(BASH)" tests/ownership/ownership_gc_comparison_smoke.sh

.PHONY: memory-boundary-composition-test-smoke
memory-boundary-composition-test-smoke:
	"$(BASH)" tests/ownership/memory_boundary_composition_smoke.sh

.PHONY: graph-cycle-reclaim-test-smoke
graph-cycle-reclaim-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/graph_cycle_reclaim_smoke.sh
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/graph_cycle_reclaim_selftest.sh

.PHONY: graph-action-scope-test-smoke
graph-action-scope-test-smoke:
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/graph_action_scope_smoke.sh
	"$(BASH)" scripts/run_rocq_toolchain.sh bash tests/ownership/graph_action_scope_selftest.sh

.PHONY: all compiler dev-compiler all-with-tests clean clean-objects clean-scratch build-resource-report build-pressure-dev-compiler build-pressure-compiler build-pressure-self-host-compiler clean-local-variant-artifacts clean-local-artifacts rebuild debug release analyze format memcheck \
        test test-parser test-datastructures test-security test-semantic test-transpile test-memory test-abi test-concurrency test-dir test-air test-rir test-mir test-hir test-all \
llvm-test llvm-test-parser llvm-test-semantic llvm-test-transpile llvm-test-memory llvm-test-concurrency llvm-test-dir llvm-test-rir llvm-test-mir llvm-test-hir backend-compare-inventory-test-smoke llvm-test-backend-compare llvm-test-all llvm-test-smoke llvm-runtime-aggregate-return-abi-test-smoke tooling-conformance-test-smoke stdlib-test-smoke stage4-determinism-test-smoke filesystem-directory-walk-test-smoke module-test-smoke package-module-resolver-test-smoke unicode-policy-test-smoke build-source-inventory-test-smoke ci-step-runner-test-smoke observability-schema-test-smoke memory-concurrency-model-test-smoke documentation-quality-test-smoke grammar-examples-compile-test-smoke verification-methodology-test-smoke proof-spine-test-smoke self-host-preparation-test-smoke self-host-preparation-platform-test-smoke self-host-preparation-contract-test-smoke self-host-preparation-platform-parity-test-smoke self-host-preparation-parity-test-smoke self-host-preparation-exhaustive-parity-test-smoke self-host-runtime-boundary-parity-test-smoke self-host-air-graph-consumer-parity-test-smoke self-host-diagnostic-catalog-parity-test-smoke self-host-ast-read-surface-parity-test-smoke self-host-abi-layout-row-parity-test-smoke self-host-runtime-call-abi-row-parity-test-smoke self-host-compatibility-evolution-parity-test-smoke self-host-compatibility-corpus-parity-test-smoke self-host-semantic-parity-test-smoke self-host-semantic-selfcheck-test-smoke self-host-completeness-smoke self-host-completeness-incremental-cache-parity-test-smoke self-host-completeness-impact-test-smoke self-host-completeness-impact-planner-test-smoke self-host-completeness-impact-runner-test-smoke self-host-linter-parity-test-smoke self-host-backend-tri-compare-test-smoke self-host-backend-tri-compare-extended-test-smoke self-host-lexer-parity-test-smoke self-host-parser-parity-test-smoke self-host-codegen-parity-test-smoke self-host-codegen-assignment-projection-parity-test-smoke self-host-codegen-bootstrap-test-smoke self-host-mir-json-parity-test-smoke self-host-fuzz-backend-generator-parity-test-smoke fuzz-backend-parity-test-smoke fuzz-backend-parity-matrix-test-smoke self-host-component-contract-test-smoke self-host-hard-contract-test-smoke self-host-intent-observability-runtime-test-smoke self-host-compiler-world-contract-test-smoke self-host-lex-minimal-parity-test-smoke debug-hygiene-test-smoke release-primary-debug-section-hygiene-test-smoke memory-string-safety-test-smoke security-portability-contract-test-smoke llvm-campaign-projection-test-smoke llvm-dnd-campaign-test-smoke beta-readiness-checklist-test-smoke dogfood-webgl-test-smoke wasm-backend-parity-test-smoke formal-semantics-test-smoke proof-carrying-pipeline-test-smoke proof-carrying-adequacy-test-smoke air-drift-test-smoke air-json-schema-test-smoke air-backend-nonimpact-test-smoke air-backend-nonimpact-full-test-smoke air-strict-backend-compare-test-smoke codegen-determinism-test-smoke runtime-none-contract-test-smoke raw-escape-contract-test-smoke semantic-inc-size-test-smoke semantic-tu-size-test-smoke production-header-size-test-smoke production-c-size-test-smoke examples-inventory-test-smoke backend-inc-size-test-smoke test-inc-size-test-smoke transpile-strict-source-test-smoke source-test-harness-compile-test-smoke semantic-core-shape-test-smoke type-resolution-dag-test-smoke semantic-fixture-isolation-test-smoke diagnostic-registry-test-smoke layered-diagnostics-contract-test-smoke runtime-panic-abi-test-smoke runtime-panic-codegen-test-smoke slot-contract-test-smoke mir-param-carriage-test-smoke runtime-frontier-contract-test-smoke runtime-frontier-policy-test-smoke perf-contract-test-smoke backend-fail-closed-test-smoke worker-boundary-ub-test-smoke perf-c-baseline-test-smoke evidence-guard-amortization-test-smoke parser-lexer-diagnostic-test-smoke diagnostics-json-test-smoke cfg-body-dataflow-test-smoke loop-flow-summary-test-smoke mir-declaration-inventory-test-smoke example-test-smoke ci-linux ci-macos ci-windows check-build-tools check-security-toolchain check-linux-toolchain check-macos-toolchain check-windows-toolchain \
 example-hello example-slots llvm emit-llvm-% lsp post-selfhost-validation-manifest-test-smoke parallel-backpressure-stress-test-smoke channel-pool-starvation-test-smoke nested-parallel-witness-test-smoke parallel-worker-invariance-test-smoke parallel-budget-chunk-charge-test-smoke parallel-join-emit-shape-test-smoke selfhost-parallel-chunk-policy-test-smoke selfhost-parallel-lane-policy-test-smoke selfhost-spawn-lane-plan-test-smoke mn-executor-test-smoke parallel-pool-inactive-witness-test-smoke selfhost-reachability-contract-test-smoke parallel-production-contract-test-smoke function-param-flow-summary-test-smoke surface-boundary-hygiene-test-smoke adversarial-input-test-smoke emitted-c-warning-clean-test-smoke backend-compare-bc-on-test-smoke fuzz-backend-parity-campaign-test-smoke redteam-repair-contract-test-smoke ci-push-linux ci-push-macos ci-push-windows self-host-preparation-platform-parser-parity-test-smoke self-host-preparation-platform-semantic-parity-test-smoke self-host-preparation-platform-codegen-parity-test-smoke self-host-preparation-platform-driver-parity-test-smoke
.PHONY: self-host-builtin-signature-registry-test-smoke self-host-codegen-bootstrap-seed-test-smoke self-host-codegen-role-receiver-admission-test-smoke self-host-driver-bootstrap-test-smoke self-host-driver-bootstrap-full-test-smoke self-host-driver-bootstrap-full-pressure-body-test-smoke self-host-bootstrap-policy-corpus-test-smoke self-host-driver-rung0-parity-test-smoke self-host-driver-rung1-parity-test-smoke self-host-driver-rung2-body-parity-test-smoke self-host-hard-driver-rung2-parity-test-smoke self-host-hard-driver-rung2-parity-full-test-smoke self-host-mir-abi-first-test-smoke self-host-lsp-diagnostics-parity-test-smoke self-host-lsp-live-session-parity-test-smoke self-host-progress-metric-test-smoke sot-authority-adequacy-test-smoke sot-authority-edge-test-smoke self-host-compiler self-host-lsp self-host-intent-observability-mir-identity-test-smoke self-host-canonical-mir-verified-projection-test-smoke self-host-canonical-mir-routine-phase-identity-test-smoke self-host-generic-specialization-identity-epoch-test-smoke self-host-public-mir-json-replacement-test-smoke self-host-public-mir-json-diagnostic-receipt-test-smoke self-host-public-machine-manifest-replacement-test-smoke self-host-public-tokens-replacement-test-smoke self-host-public-ast-replacement-test-smoke self-host-public-capability-manifest-replacement-test-smoke self-host-public-dir-replacement-test-smoke self-host-source-inspection-opt-profile-test-smoke self-host-mir-opt-profile-test-smoke self-host-llvm-ir-opt-profile-test-smoke self-host-public-llvm-ir-replacement-test-smoke self-host-public-nested-scalar-cfg-llvm-test-smoke self-host-public-llvm-ir-stdout-replacement-test-smoke self-host-public-debug-replacement-test-smoke self-host-live-replacement-test-smoke self-host-installed-driver-cli-mode-test-smoke self-host-package-command-replacement-test-smoke builtin-capability-registry-test-smoke
.PHONY: runtime-cache-identity-test-smoke arena-ledger-test-smoke runtime-context-test-smoke runtime-spawn-context-propagation-test-smoke structured-spawn-lifecycle-test-smoke hashmap-owned-string-provenance-test-smoke collection-ownership-fact-projection-test-smoke
.PHONY: parser-imported-intent-composition-test-smoke
.PHONY: pgy-math-registry-admission-test-smoke
.PHONY: pgy-math-adversarial-matrix-test-smoke
.PHONY: grammar-self-driver-test-smoke
.PHONY: artifact-atomic-runtime-test-smoke artifact-atomic-transaction-test-smoke
.PHONY: self-host-backend-abi-layout-contract-parity-test-smoke self-host-sandbox-capability-parity-test-smoke
.PHONY: stable-identity-test-smoke
.PHONY: semantic-declaration-identity-test-smoke
.PHONY: hir-routine-identity-test-smoke dir-domain-identity-test-smoke verified-projection-plan-test-smoke artifact-zone-plan-identity-test-smoke target-capability-test-smoke machine-layer-manifest-test-smoke machine-layer-core-test-smoke machine-layer-pipeline-test-smoke
.PHONY: lexer-token-stream-anchor-test-smoke source-module-graph-test-smoke iteration-type-fact-test-smoke compatibility-evolution-native-test-smoke
.PHONY: self-host-preparation-impact-test-smoke self-host-preparation-impact-changed-paths-test-smoke
.PHONY: machine-neutral-status air-erasure-gate border-registry-test-smoke axis-carriage-probe-test-smoke generic-falsification-test-smoke parallel-capture-reach-test-smoke generic-nested-failclosed-test-smoke text-builder-owner-test-smoke axis-composition-test-smoke sandbox-symlink-nofollow-test-smoke
.PHONY: test-asan asan-uaf-witness-test-smoke mir-parallel-capture-allocation-test-smoke test-tsan tsan-race-witness-test-smoke emitted-c-sanitizer-test-smoke

ifeq ($(filter clean clean-objects,$(MAKECMDGOALS)),)
# Explicit empty rule for the generated .d files. Without it GNU make runs
# an implicit-rule search for every included .d file against every pattern
# rule in this Makefile, and at ~900 .d files that search dominates the
# no-op parse floor (measured 2026-07-12 on Windows: no-op `make pgy` was
# 10.6s, ~8s of it that search; with this rule 2.7s). The .d files are
# -MMD side effects of compilation with no producing rule of their own, so
# declaring them unremakable changes no build behavior.
$(ALL_DEP_FILES): ;
-include $(ALL_DEP_FILES)
endif

# Physical release of checked borrowed concatenation call results.
region-call-temporary-test-smoke: $(PGY)
	PGY_BIN="$(abspath $(PGY))" bash tests/ownership/region_call_temporary_smoke.sh
.PHONY: region-call-temporary-test-smoke
