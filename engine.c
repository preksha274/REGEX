/* Regex engine: postfix (stack) -> NFA (Thompson) -> DFA (subset construction) */
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#define MAXP 100          /* longest pattern */
#define MAXN 400          /* NFA states */
#define MAXD 200          /* DFA states */
enum { OR = 256, CAT, STAR, PLUS, QUES, OPEN };   /* below 256 = literal */

typedef struct { int ch, next, e1, e2; } State;   /* -1 means no edge */
typedef struct { int start, accept; } Frag;

static State nfa[MAXN];
static int nstates;
static char sets[MAXD][MAXN];   /* NFA states inside each DFA state */
static int dfa[MAXD][256];
static char *out;
static int len, cap;

static void add(const char *fmt, ...) {           /* safe append to output */
    va_list ap;
    if (len >= cap - 1) return;
    va_start(ap, fmt);
    len += vsnprintf(out + len, cap - len, fmt, ap);
    va_end(ap);
    if (len > cap - 1) len = cap - 1;
}

static int prec(int op) { return op == OR ? 1 : op == CAT ? 2 : 0; }

/* Shunting-yard. Returns postfix length, or -1 if the pattern is wrong. */
static int to_postfix(const char *p, int *post) {
    int stack[3 * MAXP], top = 0, n = 0, need = 1;   /* need = expecting a value */
    if (!*p || strlen(p) > MAXP) return -1;
    for (; *p; p++) {
        unsigned char c = *p;
        if (c >= 128) return -1;
        if (c == '*' || c == '+' || c == '?') {
            if (need) return -1;
            post[n++] = c == '*' ? STAR : c == '+' ? PLUS : QUES;
        } else if (c == '|') {
            if (need) return -1;
            while (top && prec(stack[top-1]) >= 1) post[n++] = stack[--top];
            stack[top++] = OR; need = 1;
        } else if (c == ')') {
            if (need) return -1;
            while (top && stack[top-1] != OPEN) post[n++] = stack[--top];
            if (!top) return -1;
            top--;
        } else {                       /* '(' or a literal */
            if (!need) {               /* insert hidden concatenation */
                while (top && prec(stack[top-1]) >= 2) post[n++] = stack[--top];
                stack[top++] = CAT;
            }
            if (c == '(') { stack[top++] = OPEN; need = 1; }
            else {
                if (c == '\\' && !(c = *++p)) return -1;
                if (c >= 128) return -1;
                post[n++] = c; need = 0;
            }
        }
    }
    if (need) return -1;
    while (top) {
        if (stack[top-1] == OPEN) return -1;
        post[n++] = stack[--top];
    }
    return n;
}

static int new_state(void) {
    nfa[nstates] = (State){ -1, -1, -1, -1 };
    return nstates++;
}

static void eps(int from, int to) {
    if (nfa[from].e1 < 0) nfa[from].e1 = to; else nfa[from].e2 = to;
}

/* Thompson's construction using a stack of fragments */
static Frag build(const int *post, int n) {
    Frag st[2 * MAXP], a, b, f;
    int top = 0;
    nstates = 0;
    for (int i = 0; i < n; i++) {
        int t = post[i];
        if (t == CAT) {
            b = st[--top]; a = st[--top];
            eps(a.accept, b.start);
            f = (Frag){ a.start, b.accept };
        } else {
            if (t == OR) { b = st[--top]; a = st[--top]; }
            else if (t > 255) a = st[--top];
            f.start = new_state(); f.accept = new_state();
            if (t < 256) { nfa[f.start].ch = t; nfa[f.start].next = f.accept; }
            else if (t == OR) {
                eps(f.start, a.start); eps(f.start, b.start);
                eps(a.accept, f.accept); eps(b.accept, f.accept);
            } else {
                eps(f.start, a.start);
                if (t != PLUS) eps(f.start, f.accept);
                if (t != QUES) eps(a.accept, a.start);
                eps(a.accept, f.accept);
            }
        }
        st[top++] = f;
    }
    return st[0];
}

/* epsilon-closure: depth-first search with a stack */
static void closure(char *set) {
    int stack[MAXN], top = 0;
    for (int i = 0; i < nstates; i++) if (set[i]) stack[top++] = i;
    while (top) {
        int s = stack[--top];
        int e[2] = { nfa[s].e1, nfa[s].e2 };
        for (int k = 0; k < 2; k++)
            if (e[k] >= 0 && !set[e[k]]) { set[e[k]] = 1; stack[top++] = e[k]; }
    }
}

static int step(const char *from, int c, char *to) {
    int any = 0;
    memset(to, 0, MAXN);
    for (int i = 0; i < nstates; i++)
        if (from[i] && nfa[i].ch == c) { to[nfa[i].next] = 1; any = 1; }
    if (any) closure(to);
    return any;
}

/* Subset construction. New DFA states are processed in queue (BFS) order. */
static int make_dfa(int start, const char *used) {
    int count = 1;
    char next[MAXN];
    memset(sets[0], 0, MAXN);
    sets[0][start] = 1;
    closure(sets[0]);
    for (int d = 0; d < count; d++)
        for (int c = 0; c < 256; c++) {
            int j;
            dfa[d][c] = -1;
            if (!used[c] || !step(sets[d], c, next)) continue;
            for (j = 0; j < count && memcmp(sets[j], next, MAXN); j++) ;
            if (j == count) {
                if (count == MAXD) return -1;
                memcpy(sets[count++], next, MAXN);
            }
            dfa[d][c] = j;
        }
    return count;
}

void run_regex(const char *pattern, const char *text, char *buf, int size) {
    int post[3 * MAXP];
    char cur[MAXN], next[MAXN], used[256] = {0};
    out = buf; cap = size; len = 0; out[0] = 0;

    int n = to_postfix(pattern, post);
    if (n < 0) { add("ERROR: invalid pattern\n"); return; }
    Frag f = build(post, n);
    for (int i = 0; i < nstates; i++) if (nfa[i].ch >= 0) used[nfa[i].ch] = 1;
    int count = make_dfa(f.start, used);
    if (count < 0) { add("ERROR: more than %d DFA states\n", MAXD); return; }

    memcpy(cur, sets[0], MAXN);                    /* NFA simulation */
    for (const char *t = text; *t; t++) {
        step(cur, (unsigned char)*t, next);
        memcpy(cur, next, MAXN);
    }
    int d = 0;                                     /* DFA simulation */
    for (const char *t = text; *t && d >= 0; t++) d = dfa[d][(unsigned char)*t];

    add("NFA: %s\n", cur[f.accept] ? "MATCH" : "NO MATCH");
    add("DFA: %s\n\nPostfix (. = concat): ", d >= 0 && sets[d][f.accept] ? "MATCH" : "NO MATCH");
    for (int i = 0; i < n; i++) {
        if (post[i] > 255) add("%c", "|.*+?"[post[i] - OR]);
        else if (strchr("|.*+?()\\", post[i])) add("\\%c", post[i]);
        else add("%c", post[i]);
    }

    add("\n\nNFA (start q%d, accept q%d)\n", f.start, f.accept);
    for (int i = 0; i < nstates; i++) {
        if (nfa[i].ch >= 0) add("q%d --%c--> q%d\n", i, nfa[i].ch, nfa[i].next);
        if (nfa[i].e1 >= 0) add("q%d --eps--> q%d\n", i, nfa[i].e1);
        if (nfa[i].e2 >= 0) add("q%d --eps--> q%d\n", i, nfa[i].e2);
    }

    add("\nDFA (start D0, * = accept)\n");
    for (int i = 0; i < count; i++) {
        add("D%d%s {", i, sets[i][f.accept] ? "*" : "");
        for (int s = 0; s < nstates; s++) if (sets[i][s]) add(" q%d", s);
        add(" } :");
        for (int c = 0; c < 256; c++)
            if (used[c] && dfa[i][c] >= 0) add("  %c->D%d", c, dfa[i][c]);
        add("\n");
    }
}
