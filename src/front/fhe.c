/* FHE op graph lowering and in-process E-5 noise / plain checker (S7 U3).
 * C99 and TinyCC safe: no 128-bit integers, exhaustive enum switches. */
#include "fhe.h"

#include <stdlib.h>
#include <string.h>

#define FHE_MEMO_CAP 8192u
#define FHE_LOWER_DEPTH_MAX 4096u
#define FHE_PI_SCAN_MAX 64u

/* ---- Shared helpers for FheNodeOp ---- */

static uint32_t fhe_op_argc(FheNodeOp op) {
  switch (op) {
    case FHE_NODE_INPUT:
    case FHE_NODE_CONST:
    case FHE_NODE_BK:
      return 0u;
    case FHE_NODE_NOT:
    case FHE_NODE_BOOT:
      return 1u;
    case FHE_NODE_AND:
    case FHE_NODE_OR:
    case FHE_NODE_XOR:
      return 2u;
    case FHE_NODE_MUX:
      return 3u;
  }
  return 0u;
}

static int fhe_op_is_gate(FheNodeOp op) {
  switch (op) {
    case FHE_NODE_AND:
    case FHE_NODE_OR:
    case FHE_NODE_XOR:
    case FHE_NODE_MUX:
      return 1;
    case FHE_NODE_INPUT:
    case FHE_NODE_CONST:
    case FHE_NODE_BK:
    case FHE_NODE_NOT:
    case FHE_NODE_BOOT:
      return 0;
  }
  return 0;
}

/* ---- Plain semantics (u3-design section 2) ---- */

typedef struct {
  uint64_t key;
  uint8_t bit;
} FhePlainVal;

static uint8_t fhe_view_bit(uint64_t k, uint64_t ct_key, uint8_t ct_bit) {
  return ct_key == k ? ct_bit : (uint8_t)((k ^ ct_key) & 1u);
}

static void fhe_eval_plain(const FheGraph *g, const uint8_t ct_rank[FHE_MAX_INPUTS],
                           FhePlainVal *vals, const char *in_bits,
                           char out_bits[FHE_MAX_OUTPUTS + 1u]) {
  uint32_t i;
  uint32_t j;
  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_NODE_INPUT:
        vals[i].key = g->key;
        switch (g->inputs[n->input]) {
          case FHE_IN_CT:
            vals[i].bit = (uint8_t)(in_bits[ct_rank[n->input]] - '0');
            break;
          case FHE_IN_BK:
            vals[i].bit = 0u;
            break;
        }
        break;
      case FHE_NODE_CONST:
        vals[i].key = n->key;
        vals[i].bit = n->bit;
        break;
      case FHE_NODE_BK:
        vals[i].key = n->key;
        vals[i].bit = 0u;
        break;
      case FHE_NODE_NOT:
        vals[i].key = vals[n->args[0]].key;
        vals[i].bit = (uint8_t)(1u - vals[n->args[0]].bit);
        break;
      case FHE_NODE_AND: {
        uint64_t k = vals[n->bk].key;
        uint8_t a = fhe_view_bit(k, vals[n->args[0]].key, vals[n->args[0]].bit);
        uint8_t b = fhe_view_bit(k, vals[n->args[1]].key, vals[n->args[1]].bit);
        vals[i].key = k;
        vals[i].bit = (uint8_t)(a & b);
        break;
      }
      case FHE_NODE_OR: {
        uint64_t k = vals[n->bk].key;
        uint8_t a = fhe_view_bit(k, vals[n->args[0]].key, vals[n->args[0]].bit);
        uint8_t b = fhe_view_bit(k, vals[n->args[1]].key, vals[n->args[1]].bit);
        vals[i].key = k;
        vals[i].bit = (uint8_t)(a | b);
        break;
      }
      case FHE_NODE_XOR: {
        uint64_t k = vals[n->bk].key;
        uint8_t a = fhe_view_bit(k, vals[n->args[0]].key, vals[n->args[0]].bit);
        uint8_t b = fhe_view_bit(k, vals[n->args[1]].key, vals[n->args[1]].bit);
        vals[i].key = k;
        vals[i].bit = (uint8_t)(a ^ b);
        break;
      }
      case FHE_NODE_MUX: {
        uint64_t k = vals[n->bk].key;
        uint8_t s = fhe_view_bit(k, vals[n->args[0]].key, vals[n->args[0]].bit);
        uint8_t t = fhe_view_bit(k, vals[n->args[1]].key, vals[n->args[1]].bit);
        uint8_t e = fhe_view_bit(k, vals[n->args[2]].key, vals[n->args[2]].bit);
        vals[i].key = k;
        vals[i].bit = s ? t : e;
        break;
      }
      case FHE_NODE_BOOT: {
        uint64_t k = vals[n->bk].key;
        vals[i].key = k;
        vals[i].bit = fhe_view_bit(k, vals[n->args[0]].key, vals[n->args[0]].bit);
        break;
      }
    }
  }
  for (j = 0u; j < g->output_count; j++) {
    uint32_t out_i = g->outputs[j];
    out_bits[j] = (char)('0' + fhe_view_bit(g->key, vals[out_i].key, vals[out_i].bit));
  }
  out_bits[g->output_count] = '\0';
}

/* ---- In-process check (u3-design section 3) ---- */

static int fhe_bit_str_ok(const char *s, uint32_t want_len) {
  uint32_t i;
  for (i = 0u; i < want_len; i++) {
    if (s[i] != '0' && s[i] != '1')
      return 0;
  }
  return s[want_len] == '\0';
}

int fhe_check(const FheGraph *g, Diag *diag) {
  uint8_t ct_rank[FHE_MAX_INPUTS];
  uint8_t used_in[FHE_MAX_INPUTS];
  uint8_t is_ct[FHE_MAX_NODES];
  uint8_t depth[FHE_MAX_NODES];
  uint32_t ct_count = 0u;
  uint32_t i;
  uint32_t j;
  uint32_t r;
  FhePlainVal *vals;

  if (g == NULL)
    return diag_fail(diag, "FHE_CHECK", NULL, "null FHE graph");
  if (g->input_count > FHE_MAX_INPUTS)
    return diag_fail(diag, "FHE_CHECK", g->name, "input count exceeds %u", FHE_MAX_INPUTS);
  if (g->node_count == 0u || g->node_count > FHE_MAX_NODES || g->nodes == NULL)
    return diag_fail(diag, "FHE_CHECK", g->name, "node count must be 1..%u", FHE_MAX_NODES);
  if (g->output_count == 0u || g->output_count > FHE_MAX_OUTPUTS)
    return diag_fail(diag, "FHE_CHECK", g->name, "output count must be 1..%u", FHE_MAX_OUTPUTS);
  if (g->witness_count == 0u || g->witness_count > FHE_MAX_WITNESS || g->witness == NULL)
    return diag_fail(diag, "FHE_CHECK", g->name, "witness count must be 1..%u", FHE_MAX_WITNESS);

  for (i = 0u; i < g->input_count; i++) {
    switch (g->inputs[i]) {
      case FHE_IN_BK:
        ct_rank[i] = 0u;
        break;
      case FHE_IN_CT:
        ct_rank[i] = (uint8_t)ct_count;
        ct_count++;
        break;
    }
  }

  /* 1. Structure (FHE_CHECK) */
  memset(used_in, 0, sizeof used_in);
  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_NODE_INPUT:
        if (n->input >= g->input_count)
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: input index %u out of range",
                           (unsigned)i, (unsigned)n->input);
        if (used_in[n->input])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: duplicate input index %u",
                           (unsigned)i, (unsigned)n->input);
        used_in[n->input] = 1u;
        switch (g->inputs[n->input]) {
          case FHE_IN_CT:
            is_ct[i] = 1u;
            break;
          case FHE_IN_BK:
            is_ct[i] = 0u;
            break;
        }
        break;
      case FHE_NODE_CONST:
        if (n->bit > 1u)
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: const bit must be 0 or 1", (unsigned)i);
        is_ct[i] = 1u;
        break;
      case FHE_NODE_BK:
        is_ct[i] = 0u;
        break;
      case FHE_NODE_NOT:
        if (n->args[0] >= i || !is_ct[n->args[0]])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid ct arg %u",
                           (unsigned)i, (unsigned)n->args[0]);
        is_ct[i] = 1u;
        break;
      case FHE_NODE_AND:
      case FHE_NODE_OR:
      case FHE_NODE_XOR:
        if (n->bk >= i || is_ct[n->bk])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid bk ref %u",
                           (unsigned)i, (unsigned)n->bk);
        if (n->args[0] >= i || !is_ct[n->args[0]] || n->args[1] >= i || !is_ct[n->args[1]])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid ct arg", (unsigned)i);
        is_ct[i] = 1u;
        break;
      case FHE_NODE_MUX:
        if (n->bk >= i || is_ct[n->bk])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid bk ref %u",
                           (unsigned)i, (unsigned)n->bk);
        if (n->args[0] >= i || !is_ct[n->args[0]] ||
            n->args[1] >= i || !is_ct[n->args[1]] ||
            n->args[2] >= i || !is_ct[n->args[2]])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid ct arg", (unsigned)i);
        is_ct[i] = 1u;
        break;
      case FHE_NODE_BOOT:
        if (n->bk >= i || is_ct[n->bk])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid bk ref %u",
                           (unsigned)i, (unsigned)n->bk);
        if (n->args[0] >= i || !is_ct[n->args[0]])
          return diag_fail(diag, "FHE_CHECK", g->name, "node %u: invalid ct arg %u",
                           (unsigned)i, (unsigned)n->args[0]);
        is_ct[i] = 1u;
        break;
    }
  }

  for (j = 0u; j < g->output_count; j++) {
    if (g->outputs[j] >= g->node_count || !is_ct[g->outputs[j]])
      return diag_fail(diag, "FHE_CHECK", g->name, "output %u: invalid ct node %u",
                       (unsigned)j, (unsigned)g->outputs[j]);
  }

  for (r = 0u; r < g->witness_count; r++) {
    if (!fhe_bit_str_ok(g->witness[r].in, ct_count))
      return diag_fail(diag, "FHE_CHECK", g->name, "witness[%u]: bad in bit string", (unsigned)r);
    if (!fhe_bit_str_ok(g->witness[r].out, g->output_count))
      return diag_fail(diag, "FHE_CHECK", g->name, "witness[%u]: bad out bit string", (unsigned)r);
  }

  /* 2. Noise, E-5 (FHE_NOISE): pass (a) for all nodes, then pass (b) */
  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    switch (n->op) {
      case FHE_NODE_INPUT:
      case FHE_NODE_CONST:
      case FHE_NODE_BK:
      case FHE_NODE_BOOT:
        depth[i] = 0u;
        break;
      case FHE_NODE_NOT:
        depth[i] = depth[n->args[0]];
        break;
      case FHE_NODE_AND:
      case FHE_NODE_OR:
      case FHE_NODE_XOR: {
        uint8_t md = depth[n->args[0]];
        if (depth[n->args[1]] > md)
          md = depth[n->args[1]];
        if (md >= 1u)
          return diag_fail(diag, "FHE_NOISE", g->name, "noise depth 2 at node %u", (unsigned)i);
        depth[i] = 1u;
        break;
      }
      case FHE_NODE_MUX: {
        uint8_t md = depth[n->args[0]];
        if (depth[n->args[1]] > md)
          md = depth[n->args[1]];
        if (depth[n->args[2]] > md)
          md = depth[n->args[2]];
        if (md >= 1u)
          return diag_fail(diag, "FHE_NOISE", g->name, "noise depth 2 at node %u", (unsigned)i);
        depth[i] = 1u;
        break;
      }
    }
  }

  for (i = 0u; i < g->node_count; i++) {
    const FheNode *n = &g->nodes[i];
    uint32_t a;
    uint32_t argc;
    if (n->op == FHE_NODE_BOOT)
      continue;
    argc = fhe_op_argc(n->op);
    for (a = 0u; a < argc; a++) {
      if (fhe_op_is_gate(g->nodes[n->args[a]].op))
        return diag_fail(diag, "FHE_NOISE", g->name, "gate node %u has no boot",
                         (unsigned)n->args[a]);
    }
  }
  for (j = 0u; j < g->output_count; j++) {
    if (fhe_op_is_gate(g->nodes[g->outputs[j]].op))
      return diag_fail(diag, "FHE_NOISE", g->name, "gate node %u has no boot",
                       (unsigned)g->outputs[j]);
  }

  /* 3. Plain agreement (FHE_CHECK) */
  vals = malloc((size_t)g->node_count * sizeof *vals);
  if (vals == NULL)
    return diag_fail(diag, "OOM", g->name, "out of memory");
  for (r = 0u; r < g->witness_count; r++) {
    char got[FHE_MAX_OUTPUTS + 1u];
    fhe_eval_plain(g, ct_rank, vals, g->witness[r].in, got);
    if (memcmp(got, g->witness[r].out, (size_t)g->output_count) != 0) {
      free(vals);
      return diag_fail(diag, "FHE_CHECK", g->name,
                       "witness[%u]: plain eval '%s' disagrees with eval '%s'",
                       (unsigned)r, got, g->witness[r].out);
    }
  }
  free(vals);
  return 1;
}

/* ---- Lowering from evaluated stuck Values (u3-design section 1) ---- */

typedef struct {
  const Value *key;
  uint32_t idx;
  uint8_t is_ct;
} FheMemoEntry;

typedef struct {
  Machine *m;
  const char *name;
  FheInKind inputs[FHE_MAX_INPUTS];
  uint32_t input_count;
  int32_t input_node[FHE_MAX_INPUTS];
  FheNode nodes[FHE_MAX_NODES];
  uint32_t node_count;
  FheMemoEntry *memo;
  uint32_t depth;
} FheLower;

static size_t fhe_ptr_hash(const Value *p) {
  uintptr_t x = (uintptr_t)p;
  x ^= x >> 17;
  x *= (uintptr_t)0x9E3779B9u;
  x ^= x >> 13;
  return (size_t)(x & (FHE_MEMO_CAP - 1u));
}

static int fhe_memo_get(const FheLower *l, const Value *key, uint32_t *out_idx, uint8_t *out_ct) {
  size_t slot = fhe_ptr_hash(key);
  size_t step;
  for (step = 0u; step < FHE_MEMO_CAP; step++) {
    const FheMemoEntry *e = &l->memo[(slot + step) & (FHE_MEMO_CAP - 1u)];
    if (e->key == NULL)
      return 0;
    if (e->key == key) {
      *out_idx = e->idx;
      *out_ct = e->is_ct;
      return 1;
    }
  }
  return 0;
}

static void fhe_memo_put(FheLower *l, const Value *key, uint32_t idx, uint8_t is_ct) {
  size_t slot = fhe_ptr_hash(key);
  size_t step;
  for (step = 0u; step < FHE_MEMO_CAP; step++) {
    FheMemoEntry *e = &l->memo[(slot + step) & (FHE_MEMO_CAP - 1u)];
    if (e->key == NULL || e->key == key) {
      e->key = key;
      e->idx = idx;
      e->is_ct = is_ct;
      return;
    }
  }
}

static int fhe_emit_node(FheLower *l, const FheNode *n, uint32_t *out_idx) {
  if (l->node_count >= FHE_MAX_NODES)
    return diag_fail(l->m->diag, "FHE_LOWER", l->name, "FHE graph exceeds %u nodes", FHE_MAX_NODES);
  l->nodes[l->node_count] = *n;
  *out_idx = l->node_count;
  l->node_count++;
  return 1;
}

static int fhe_lower_bk(FheLower *l, const Value *v, uint32_t *out_idx) {
  uint32_t idx;
  uint8_t is_ct;
  FheNode n;
  if (v == NULL)
    return l->m->diag->set ? 0 : diag_fail(l->m->diag, "OOM", l->name, "out of memory");
  if (l->depth >= FHE_LOWER_DEPTH_MAX)
    return diag_fail(l->m->diag, "FHE_LOWER", l->name, "FHE term exceeds depth %u", FHE_LOWER_DEPTH_MAX);
  if (fhe_memo_get(l, v, &idx, &is_ct)) {
    if (is_ct)
      return diag_fail(l->m->diag, "FHE_LOWER", l->name, "expected a Bk value, found a Ct node");
    *out_idx = idx;
    return 1;
  }
  memset(&n, 0, sizeof n);
  if (v->kind == VAL_VAR) {
    uint32_t in_i;
    if (v->nat >= (uint64_t)l->input_count || l->inputs[v->nat] != FHE_IN_BK)
      return diag_fail(l->m->diag, "FHE_LOWER", l->name, "unexpected variable in Bk position");
    in_i = (uint32_t)v->nat;
    if (l->input_node[in_i] >= 0) {
      *out_idx = (uint32_t)l->input_node[in_i];
      return 1;
    }
    n.op = FHE_NODE_INPUT;
    n.input = in_i;
    if (!fhe_emit_node(l, &n, &idx))
      return 0;
    l->input_node[in_i] = (int32_t)idx;
    fhe_memo_put(l, v, idx, 0u);
    *out_idx = idx;
    return 1;
  }
  if (val_is(v, OP_BK_VAL) && v->argc == 1u && v->args[0]->kind == VAL_NAT) {
    n.op = FHE_NODE_BK;
    n.key = v->args[0]->nat;
    if (!fhe_emit_node(l, &n, &idx))
      return 0;
    fhe_memo_put(l, v, idx, 0u);
    *out_idx = idx;
    return 1;
  }
  return diag_fail(l->m->diag, "FHE_LOWER", l->name, "unsupported Bk form in FHE graph");
}

static int fhe_lower_ct(FheLower *l, const Value *v, uint32_t *out_idx) {
  uint32_t idx;
  uint8_t is_ct;
  FheNode n;
  if (v == NULL)
    return l->m->diag->set ? 0 : diag_fail(l->m->diag, "OOM", l->name, "out of memory");
  if (l->depth >= FHE_LOWER_DEPTH_MAX)
    return diag_fail(l->m->diag, "FHE_LOWER", l->name, "FHE term exceeds depth %u", FHE_LOWER_DEPTH_MAX);
  if (fhe_memo_get(l, v, &idx, &is_ct)) {
    if (!is_ct)
      return diag_fail(l->m->diag, "FHE_LOWER", l->name, "expected a Ct value, found a Bk node");
    *out_idx = idx;
    return 1;
  }
  memset(&n, 0, sizeof n);
  if (v->kind == VAL_VAR) {
    uint32_t in_i;
    if (v->nat >= (uint64_t)l->input_count || l->inputs[v->nat] != FHE_IN_CT)
      return diag_fail(l->m->diag, "FHE_LOWER", l->name, "unexpected variable in Ct position");
    in_i = (uint32_t)v->nat;
    if (l->input_node[in_i] >= 0) {
      *out_idx = (uint32_t)l->input_node[in_i];
      return 1;
    }
    n.op = FHE_NODE_INPUT;
    n.input = in_i;
    if (!fhe_emit_node(l, &n, &idx))
      return 0;
    l->input_node[in_i] = (int32_t)idx;
    fhe_memo_put(l, v, idx, 1u);
    *out_idx = idx;
    return 1;
  }
  if (val_is(v, OP_CT_VAL) && v->argc == 2u &&
      v->args[0]->kind == VAL_NAT && v->args[1]->kind == VAL_NAT && v->args[1]->nat <= 1u) {
    n.op = FHE_NODE_CONST;
    n.key = v->args[0]->nat;
    n.bit = (uint8_t)v->args[1]->nat;
    if (!fhe_emit_node(l, &n, &idx))
      return 0;
    fhe_memo_put(l, v, idx, 1u);
    *out_idx = idx;
    return 1;
  }
  if (v->kind == VAL_STUCK) {
    if (v->op == OP_FHE_NOT && v->argc == 1u) {
      uint32_t a0;
      l->depth++;
      if (!fhe_lower_ct(l, v->args[0], &a0)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      n.op = FHE_NODE_NOT;
      n.args[0] = a0;
      if (!fhe_emit_node(l, &n, &idx))
        return 0;
      fhe_memo_put(l, v, idx, 1u);
      *out_idx = idx;
      return 1;
    }
    if ((v->op == OP_FHE_AND || v->op == OP_FHE_OR || v->op == OP_FHE_XOR) && v->argc == 3u) {
      uint32_t bk_idx;
      uint32_t a0;
      uint32_t a1;
      uint32_t gate_idx;
      uint32_t boot_idx;
      FheNode boot;
      l->depth++;
      if (!fhe_lower_bk(l, v->args[0], &bk_idx) ||
          !fhe_lower_ct(l, v->args[1], &a0) ||
          !fhe_lower_ct(l, v->args[2], &a1)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      n.op = v->op == OP_FHE_AND ? FHE_NODE_AND : v->op == OP_FHE_OR ? FHE_NODE_OR : FHE_NODE_XOR;
      n.bk = bk_idx;
      n.args[0] = a0;
      n.args[1] = a1;
      if (!fhe_emit_node(l, &n, &gate_idx))
        return 0;
      memset(&boot, 0, sizeof boot);
      boot.op = FHE_NODE_BOOT;
      boot.bk = bk_idx;
      boot.args[0] = gate_idx;
      if (!fhe_emit_node(l, &boot, &boot_idx))
        return 0;
      fhe_memo_put(l, v, boot_idx, 1u);
      *out_idx = boot_idx;
      return 1;
    }
    if (v->op == OP_FHE_MUX && v->argc == 4u) {
      uint32_t bk_idx;
      uint32_t a0;
      uint32_t a1;
      uint32_t a2;
      uint32_t gate_idx;
      uint32_t boot_idx;
      FheNode boot;
      l->depth++;
      if (!fhe_lower_bk(l, v->args[0], &bk_idx) ||
          !fhe_lower_ct(l, v->args[1], &a0) ||
          !fhe_lower_ct(l, v->args[2], &a1) ||
          !fhe_lower_ct(l, v->args[3], &a2)) {
        l->depth--;
        return 0;
      }
      l->depth--;
      n.op = FHE_NODE_MUX;
      n.bk = bk_idx;
      n.args[0] = a0;
      n.args[1] = a1;
      n.args[2] = a2;
      if (!fhe_emit_node(l, &n, &gate_idx))
        return 0;
      memset(&boot, 0, sizeof boot);
      boot.op = FHE_NODE_BOOT;
      boot.bk = bk_idx;
      boot.args[0] = gate_idx;
      if (!fhe_emit_node(l, &boot, &boot_idx))
        return 0;
      fhe_memo_put(l, v, boot_idx, 1u);
      *out_idx = boot_idx;
      return 1;
    }
    return diag_fail(l->m->diag, "FHE_LOWER", l->name, "unsupported stuck operation '%s' in FHE graph",
                     op_name(l->m, v->op, v->inst, v->field));
  }
  return diag_fail(l->m->diag, "FHE_LOWER", l->name, "unsupported value in FHE graph");
}

/* ---- Entry filter and program lowering ---- */

/* Returns 1 when TY is a Pi chain (1+ binders) ending in Ct, 0 when not, -1 on error. */
static int type_ends_in_ct(Machine *m, const Value *ty) {
  uint32_t level = 1000000u;
  uint32_t steps = 0u;
  if (ty == NULL || ty->kind != VAL_PI)
    return 0;
  while (ty != NULL && ty->kind == VAL_PI && steps < FHE_PI_SCAN_MAX) {
    const Value *var = val_var(m, level++);
    ty = var == NULL ? NULL : closure_apply(m, ty, var);
    steps++;
  }
  if (ty == NULL)
    return m->diag->set ? -1 : 0;
  return val_is(ty, OP_CT) ? 1 : 0;
}

static int lower_fhe_entry(Machine *m, uint32_t def_idx, FheMemoEntry *memo, FheGraph *out) {
  const DefInfo *def = &m->defs[def_idx];
  const Value *ty = def->type;
  const Value *v;
  const Value *bk1;
  const Value *ct0;
  const Value *ct1;
  FheLower low;
  uint32_t i;
  uint32_t ct_count = 0u;
  uint32_t out_node = 0u;
  uint32_t row_count;
  uint32_t r;
  uint32_t level = 1000000u;

  m->def = def->name;
  m->fuel = EVAL_FUEL_STEPS;
  if (def->law_only)
    return diag_fail(m->diag, "FHE_ENTRY", def->name, "law-only definition cannot be lowered to an FHE graph");

  memset(&low, 0, sizeof low);
  low.m = m;
  low.name = def->name;
  low.memo = memo;
  memset(memo, 0, FHE_MEMO_CAP * sizeof *memo);
  for (i = 0u; i < FHE_MAX_INPUTS; i++)
    low.input_node[i] = -1;

  while (ty != NULL && ty->kind == VAL_PI) {
    FheInKind kind;
    const Value *var;
    if (val_is(ty->dom, OP_BK)) {
      kind = FHE_IN_BK;
    } else if (val_is(ty->dom, OP_CT)) {
      kind = FHE_IN_CT;
      ct_count++;
    } else {
      return diag_fail(m->diag, "FHE_ENTRY", def->name, "FHE entry binder must have type Bk or Ct");
    }
    if (low.input_count >= FHE_MAX_INPUTS)
      return diag_fail(m->diag, "FHE_LOWER", def->name, "FHE entry exceeds %u inputs", FHE_MAX_INPUTS);
    low.inputs[low.input_count++] = kind;
    var = val_var(m, level++);
    ty = var == NULL ? NULL : closure_apply(m, ty, var);
  }
  if (ty == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
  if (!val_is(ty, OP_CT) || low.input_count == 0u)
    return diag_fail(m->diag, "FHE_ENTRY", def->name, "FHE entry must be a function ending in Ct");

  m->fuel = EVAL_FUEL_STEPS;
  v = def_value(m, def_idx);
  for (i = 0u; i < low.input_count && v != NULL; i++) {
    const Value *arg = val_var(m, i);
    v = arg == NULL ? NULL : apply_value(m, v, arg);
  }
  if (v == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");

  if (!fhe_lower_ct(&low, v, &out_node))
    return 0;

  memset(out, 0, sizeof *out);
  out->name = def->name;
  out->key = FHE_WITNESS_KEY;
  out->input_count = low.input_count;
  memcpy(out->inputs, low.inputs, (size_t)low.input_count * sizeof out->inputs[0]);
  out->node_count = low.node_count;
  out->nodes = arena_alloc(m->arena, (size_t)low.node_count * sizeof *out->nodes);
  if (out->nodes == NULL)
    return diag_fail(m->diag, "OOM", def->name, "out of memory");
  memcpy(out->nodes, low.nodes, (size_t)low.node_count * sizeof *out->nodes);
  out->output_count = 1u;
  out->outputs[0] = out_node;

  /* Witness rows from eval under key FHE_WITNESS_KEY (u3-design section 2). */
  row_count = ct_count <= 6u ? (1u << ct_count) : FHE_MAX_WITNESS;
  out->witness_count = row_count;
  out->witness = arena_alloc(m->arena, (size_t)row_count * sizeof *out->witness);
  if (out->witness == NULL)
    return diag_fail(m->diag, "OOM", def->name, "out of memory");

  bk1 = val_make(m, OP_BK_VAL, 0u, 1u, val_nat(m, FHE_WITNESS_KEY), NULL, NULL);
  ct0 = val_make(m, OP_CT_VAL, 0u, 2u, val_nat(m, FHE_WITNESS_KEY), val_nat(m, 0u), NULL);
  ct1 = val_make(m, OP_CT_VAL, 0u, 2u, val_nat(m, FHE_WITNESS_KEY), val_nat(m, 1u), NULL);
  if (bk1 == NULL || ct0 == NULL || ct1 == NULL)
    return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");

  for (r = 0u; r < row_count; r++) {
    uint64_t pattern = ct_count <= 6u
                           ? (uint64_t)r
                           : ((uint64_t)r + 1u) * (uint64_t)0x9E3779B97F4A7C15ULL;
    uint32_t j = 0u;
    const Value *ev;
    uint64_t cid;
    uint8_t cbit;
    uint8_t out_bit;
    m->fuel = EVAL_FUEL_STEPS;
    ev = def_value(m, def_idx);
    for (i = 0u; i < low.input_count && ev != NULL; i++) {
      switch (low.inputs[i]) {
        case FHE_IN_BK:
          ev = apply_value(m, ev, bk1);
          break;
        case FHE_IN_CT: {
          uint8_t b = ct_count <= 6u
                          ? (uint8_t)((pattern >> j) & 1u)
                          : (uint8_t)((pattern >> (63u - j)) & 1u);
          out->witness[r].in[j] = (char)('0' + b);
          j++;
          ev = apply_value(m, ev, b ? ct1 : ct0);
          break;
        }
      }
    }
    out->witness[r].in[ct_count] = '\0';
    if (ev == NULL)
      return m->diag->set ? 0 : diag_fail(m->diag, "OOM", def->name, "out of memory");
    if (!val_is(ev, OP_CT_VAL) || ev->argc != 2u ||
        ev->args[0]->kind != VAL_NAT || ev->args[1]->kind != VAL_NAT || ev->args[1]->nat > 1u)
      return diag_fail(m->diag, "FHE_CHECK", def->name, "witness eval did not reduce to a ciphertext");
    cid = ev->args[0]->nat;
    cbit = (uint8_t)ev->args[1]->nat;
    out_bit = fhe_view_bit(FHE_WITNESS_KEY, cid, cbit);
    out->witness[r].out[0] = (char)('0' + out_bit);
    out->witness[r].out[1] = '\0';
  }

  return fhe_check(out, m->diag);
}

int fhe_lower_program(Machine *m, FheProgram *prog) {
  FheGraph *graphs = arena_alloc(m->arena, ((size_t)m->def_count + 1u) * sizeof *graphs);
  FheMemoEntry *memo;
  size_t count = 0u;
  uint32_t i;

  prog->graphs = graphs;
  prog->graph_count = 0u;
  if (graphs == NULL)
    return diag_fail(m->diag, "OOM", NULL, "out of memory");

  memo = malloc(FHE_MEMO_CAP * sizeof *memo);
  if (memo == NULL)
    return diag_fail(m->diag, "OOM", NULL, "out of memory");

  for (i = 0u; i < m->def_count; i++) {
    const DefInfo *def = &m->defs[i];
    int cand;
    if (def->origin != ORIGIN_PROGRAM)
      continue;
    m->def = def->name;
    m->fuel = EVAL_FUEL_STEPS;
    cand = type_ends_in_ct(m, def->type);
    if (cand < 0) {
      free(memo);
      return 0;
    }
    if (!cand)
      continue;
    if (count >= FHE_MAX_GRAPHS) {
      free(memo);
      return diag_fail(m->diag, "FHE_LOWER", def->name, "program exceeds %u FHE graphs", FHE_MAX_GRAPHS);
    }
    if (!lower_fhe_entry(m, i, memo, &graphs[count])) {
      free(memo);
      return 0;
    }
    count++;
  }
  free(memo);

  if (count == 0u)
    return diag_fail(m->diag, "FHE_ENTRY", NULL, "program has no FHE graph entry");
  prog->graph_count = count;
  return 1;
}
