
/*
 * Copyright (C) Hanada
 */


#include <ngx_config.h>
#include <ngx_core.h>
#include <ngx_http.h>
#include <ngx_http_proxy_filter_module.h>
#include <ngx_http_proxy_module.h>


typedef struct {
    unsigned    finalized:1;
} ngx_http_proxy_filter_request_ctx_t;


typedef struct {
    ngx_str_t   name;
    ngx_uint_t  offset;
    ngx_uint_t  multi;
} ngx_http_proxy_filter_header_t;


static void *ngx_http_proxy_filter_create_main_conf(ngx_conf_t *cf);
static void ngx_http_proxy_filter_index_headers(
    ngx_http_upstream_headers_in_t *in);
static ngx_int_t ngx_http_proxy_filter_run_phase(ngx_http_request_t *r,
    ngx_uint_t phase, ngx_http_proxy_filter_ctx_t *ctx, ngx_uint_t *ran);
static ngx_int_t ngx_http_proxy_filter_run_body_phase(ngx_http_request_t *r,
    ngx_chain_t **body, ngx_uint_t *ran);


static ngx_http_module_t  ngx_http_proxy_filter_module_ctx = {
    NULL,                                    /* preconfiguration */
    NULL,                                    /* postconfiguration */

    ngx_http_proxy_filter_create_main_conf,  /* create main configuration */
    NULL,                                    /* init main configuration */

    NULL,                                    /* create server configuration */
    NULL,                                    /* merge server configuration */

    NULL,                                    /* create location configuration */
    NULL                                     /* merge location configuration */
};


ngx_module_t  ngx_http_proxy_filter_module = {
    NGX_MODULE_V1,
    &ngx_http_proxy_filter_module_ctx,       /* module context */
    NULL,                                    /* module directives */
    NGX_HTTP_MODULE,                         /* module type */
    NULL,                                    /* init master */
    NULL,                                    /* init module */
    NULL,                                    /* init process */
    NULL,                                    /* init thread */
    NULL,                                    /* exit thread */
    NULL,                                    /* exit process */
    NULL,                                    /* exit master */
    NGX_MODULE_V1_PADDING
};


static ngx_http_proxy_filter_header_t  ngx_http_proxy_filter_headers[] = {
    { ngx_string("Status"),
      offsetof(ngx_http_upstream_headers_in_t, status), 0 },
    { ngx_string("Date"),
      offsetof(ngx_http_upstream_headers_in_t, date), 0 },
    { ngx_string("Server"),
      offsetof(ngx_http_upstream_headers_in_t, server), 0 },
    { ngx_string("Connection"),
      offsetof(ngx_http_upstream_headers_in_t, connection), 1 },
    { ngx_string("Expires"),
      offsetof(ngx_http_upstream_headers_in_t, expires), 0 },
    { ngx_string("ETag"),
      offsetof(ngx_http_upstream_headers_in_t, etag), 0 },
    { ngx_string("X-Accel-Expires"),
      offsetof(ngx_http_upstream_headers_in_t, x_accel_expires), 0 },
    { ngx_string("X-Accel-Redirect"),
      offsetof(ngx_http_upstream_headers_in_t, x_accel_redirect), 0 },
    { ngx_string("X-Accel-Limit-Rate"),
      offsetof(ngx_http_upstream_headers_in_t, x_accel_limit_rate), 0 },
    { ngx_string("Content-Type"),
      offsetof(ngx_http_upstream_headers_in_t, content_type), 0 },
    { ngx_string("Content-Length"),
      offsetof(ngx_http_upstream_headers_in_t, content_length), 0 },
    { ngx_string("Last-Modified"),
      offsetof(ngx_http_upstream_headers_in_t, last_modified), 0 },
    { ngx_string("Location"),
      offsetof(ngx_http_upstream_headers_in_t, location), 0 },
    { ngx_string("Refresh"),
      offsetof(ngx_http_upstream_headers_in_t, refresh), 0 },
    { ngx_string("WWW-Authenticate"),
      offsetof(ngx_http_upstream_headers_in_t, www_authenticate), 1 },
    { ngx_string("Transfer-Encoding"),
      offsetof(ngx_http_upstream_headers_in_t, transfer_encoding), 0 },
    { ngx_string("Vary"),
      offsetof(ngx_http_upstream_headers_in_t, vary), 1 },
    { ngx_string("Cache-Control"),
      offsetof(ngx_http_upstream_headers_in_t, cache_control), 1 },
#if (NGX_EXT && NGX_HTTP_CACHE)
#ifdef NGX_HTTP_UPSTREAM_IGN_CDN_CC
    { ngx_string("CDN-Cache-Control"),
      offsetof(ngx_http_upstream_headers_in_t, cdn_cache_control), 1 },
#endif
#ifdef NGX_HTTP_UPSTREAM_IGN_PRAGMA
    { ngx_string("Pragma"),
      offsetof(ngx_http_upstream_headers_in_t, pragma), 1 },
#endif
#endif
    { ngx_string("Set-Cookie"),
      offsetof(ngx_http_upstream_headers_in_t, set_cookie), 1 },
    { ngx_null_string, 0, 0 }
};


static void *
ngx_http_proxy_filter_create_main_conf(ngx_conf_t *cf)
{
    ngx_uint_t                          i;
    ngx_http_proxy_filter_main_conf_t  *conf;

    conf = ngx_pcalloc(cf->pool, sizeof(ngx_http_proxy_filter_main_conf_t));
    if (conf == NULL) {
        return NULL;
    }

    for (i = 0; i <= NGX_HTTP_PROXY_FINALIZE_REQUEST_FILTER; i++) {
        if (ngx_array_init(&conf->phases[i], cf->pool, 1,
                           sizeof(ngx_http_proxy_filter_pt))
            != NGX_OK)
        {
            return NULL;
        }
    }

    return conf;
}


static void
ngx_http_proxy_filter_index_headers(ngx_http_upstream_headers_in_t *in)
{
    ngx_uint_t                       i;
    ngx_list_part_t                 *part;
    ngx_table_elt_t                 *h, **head, **tail;
    ngx_http_proxy_filter_header_t  *m;
    ngx_http_upstream_headers_in_t   tails;

    ngx_memzero(&tails, sizeof(ngx_http_upstream_headers_in_t));

    /*
     * Index the live list for the current header filter.  Only the final
     * upstream pass may run handlers that mutate caching, buffering or limits.
     */

    for (part = &in->headers.part; part != NULL; part = part->next) {
        h = part->elts;

        for (i = 0; i < part->nelts; i++) {
            h[i].next = NULL;

            if (h[i].hash == 0) {
                continue;
            }

            for (m = ngx_http_proxy_filter_headers; m->name.len; m++) {
                if (h[i].key.len != m->name.len
                    || ngx_strncasecmp(h[i].key.data, m->name.data, m->name.len)
                       != 0)
                {
                    continue;
                }

                head = (ngx_table_elt_t **) ((u_char *) in + m->offset);

                if (m->multi) {
                    tail = (ngx_table_elt_t **) ((u_char *) &tails + m->offset);

                    if (*tail != NULL) {
                        (*tail)->next = &h[i];

                    } else {
                        *head = &h[i];
                    }

                    *tail = &h[i];

                } else if (*head == NULL) {
                    *head = &h[i];
                }

                break;
            }
        }
    }

    h = in->content_length;
    if (h != NULL) {
        in->content_length_n = ngx_atoof(h->value.data, h->value.len);
    }

    h = in->last_modified;
    if (h != NULL) {
        in->last_modified_time = ngx_parse_http_time(h->value.data,
                                                     h->value.len);
    }

    h = in->transfer_encoding;
    if (h != NULL && h->value.len == 7
        && ngx_strncasecmp(h->value.data, (u_char *) "chunked", 7) == 0)
    {
        in->chunked = 1;
    }

    for (h = in->connection; h != NULL; h = h->next) {
        if (h->value.len >= 5
            && ngx_strlcasestrn(h->value.data, h->value.data + h->value.len,
                                (u_char *) "close", 5 - 1)
               != NULL)
        {
            in->connection_close = 1;
            break;
        }
    }
}


static ngx_int_t
ngx_http_proxy_filter_run_phase(ngx_http_request_t *r, ngx_uint_t phase,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_uint_t *ran)
{
    ngx_int_t                           rc;
    ngx_uint_t                          i;
    ngx_http_proxy_filter_pt           *h;
    ngx_http_proxy_filter_main_conf_t  *pmcf;

    if (ran != NULL) {
        *ran = 0;
    }

    if (phase > NGX_HTTP_PROXY_FINALIZE_REQUEST_FILTER) {
        return NGX_ERROR;
    }

    pmcf = ngx_http_get_module_main_conf(r, ngx_http_proxy_filter_module);
    if (pmcf == NULL || pmcf->phases[phase].nelts == 0) {
        return NGX_OK;
    }

    if (ran != NULL) {
        *ran = 1;
    }

    ctx->phase = phase;

    h = pmcf->phases[phase].elts;

    for (i = pmcf->phases[phase].nelts; i > 0; i--) {
        rc = h[i - 1](r, ctx);

        if (rc == NGX_OK) {
            return rc;
        }

        if (rc == NGX_DECLINED) {
            continue;
        }

        return rc;
    }

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_access_hook(ngx_http_request_t *r)
{
    ngx_int_t                    rc;
    ngx_http_proxy_filter_ctx_t  ctx;

    ngx_memzero(&ctx, sizeof(ngx_http_proxy_filter_ctx_t));

    rc = ngx_http_proxy_filter_run_phase(r, NGX_HTTP_PROXY_ACCESS_FILTER,
                                         &ctx, NULL);

    return rc;
}


ngx_int_t
ngx_http_proxy_filter_get_uri(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_str_t **uri)
{
    ngx_http_upstream_t  *u;

    if (ctx == NULL || uri == NULL
        || ctx->phase == NGX_HTTP_PROXY_ACCESS_FILTER)
    {
        return NGX_ERROR;
    }

    u = r->upstream;

    if (u == NULL) {
        return NGX_ERROR;
    }

    /* already set */
    if (u->uri.data != NULL) {
        *uri = &u->uri;
        return NGX_OK;
    }

    if (ctx->uri_len == 0 || ctx->uri_handler == NULL) {
        return NGX_ERROR;
    }

    u->uri.data = ngx_pnalloc(r->pool, ctx->uri_len);
    if (u->uri.data == NULL) {
        return NGX_ERROR;
    }

    if (ctx->uri_handler(r, &u->uri) != NGX_OK) {
        ngx_str_null(&u->uri);
        return NGX_ERROR;
    }

    *uri = &u->uri;

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_set_uri(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_str_t *uri)
{
    ngx_http_upstream_t  *u;

    if (ctx == NULL || uri == NULL || uri->len == 0 || uri->data == NULL
        || ctx->phase != NGX_HTTP_PROXY_REQUEST_FILTER)
    {
        ngx_log_error(NGX_LOG_ERR, r->connection->log, 0,
                      "proxy filter: invalid uri");
        return NGX_ERROR;
    }

    u = r->upstream;

    if (u == NULL) {
        return NGX_ERROR;
    }

    u->uri = *uri;

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_get_method(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_str_t **method)
{
    ngx_http_upstream_t  *u;

    if (ctx == NULL || method == NULL
        || ctx->phase == NGX_HTTP_PROXY_ACCESS_FILTER)
    {
        return NGX_ERROR;
    }

    u = r->upstream;

    if (u == NULL || u->method.data == NULL) {
        return NGX_ERROR;
    }

    *method = &u->method;

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_set_method(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_str_t *method)
{
    ngx_http_upstream_t  *u;

    if (ctx == NULL || method == NULL || method->len == 0
        || method->data == NULL || ctx->phase != NGX_HTTP_PROXY_REQUEST_FILTER)
    {
        ngx_log_error(NGX_LOG_ERR, r->connection->log, 0,
                      "proxy filter: invalid method");
        return NGX_ERROR;
    }

    u = r->upstream;

    if (u == NULL) {
        return NGX_ERROR;
    }

    u->method = *method;
    ctx->method_set = 1;

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_get_host(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx, ngx_str_t **host)
{
    ngx_http_proxy_ctx_t  *pctx;

    if (ctx == NULL || host == NULL
        || (ctx->phase != NGX_HTTP_PROXY_REQUEST_FILTER
            && ctx->phase != NGX_HTTP_PROXY_POST_REQUEST_FILTER))
    {
        return NGX_ERROR;
    }

    pctx = ngx_http_get_module_ctx(r, ngx_http_proxy_module);
    if (pctx == NULL || pctx->filter_host.len == 0) {
        return NGX_ERROR;
    }

    *host = &pctx->filter_host;

    return NGX_OK;
}


ngx_int_t
ngx_http_proxy_filter_request_hook(ngx_http_request_t *r, ngx_list_t *headers,
    size_t uri_len, ngx_http_proxy_filter_uri_pt uri_handler,
    ngx_uint_t *method_set)
{
    ngx_int_t                    rc;
    ngx_http_proxy_filter_ctx_t  ctx;

    ngx_memzero(&ctx, sizeof(ngx_http_proxy_filter_ctx_t));
    ctx.headers = headers;
    ctx.uri_len = uri_len;
    ctx.uri_handler = uri_handler;

    rc = ngx_http_proxy_filter_run_phase(r, NGX_HTTP_PROXY_REQUEST_FILTER,
                                         &ctx, NULL);

    if (rc == NGX_OK) {
        rc = ngx_http_proxy_filter_run_phase(r,
                                             NGX_HTTP_PROXY_POST_REQUEST_FILTER,
                                             &ctx, NULL);
    }

    if (method_set) {
        *method_set = ctx.method_set;
    }

    if (rc == NGX_OK) {
        return NGX_OK;
    }

    return NGX_ERROR;
}


ngx_int_t
ngx_http_proxy_filter_header_hook(ngx_http_request_t *r)
{
    ngx_int_t                           rc;
    ngx_uint_t                          i, nelts;
    ngx_http_upstream_t                *u;
    ngx_http_proxy_filter_pt           *h;
    ngx_http_proxy_filter_ctx_t         ctx;
    ngx_http_upstream_headers_in_t     *in, saved;
    ngx_http_proxy_filter_main_conf_t  *pmcf;

    u = r->upstream;
    if (u == NULL) {
        return NGX_ERROR;
    }

    pmcf = ngx_http_get_module_main_conf(r, ngx_http_proxy_filter_module);
    if (pmcf == NULL) {
        return NGX_OK;
    }

    nelts = pmcf->phases[NGX_HTTP_PROXY_HEADER_FILTER].nelts;
    if (nelts == 0) {
        return NGX_OK;
    }

    in = &u->headers_in;
    saved = *in;

    ngx_memzero(&ctx, sizeof(ngx_http_proxy_filter_ctx_t));
    ctx.phase = NGX_HTTP_PROXY_HEADER_FILTER;
    ctx.headers = &in->headers;
    ctx.headers_in = in;

    h = pmcf->phases[NGX_HTTP_PROXY_HEADER_FILTER].elts;

    for (i = nelts; i > 0; i--) {
        ngx_http_proxy_filter_index_headers(in);

        rc = h[i - 1](r, &ctx);

        /* Keep list and status edits, discard the temporary index. */

        saved.headers = in->headers;
        saved.trailers = in->trailers;
        saved.status_n = in->status_n;
        saved.status_line = in->status_line;
        *in = saved;

        if (rc == NGX_OK) {
            return NGX_OK;
        }

        if (rc == NGX_DECLINED) {
            continue;
        }

        if (rc == NGX_ERROR) {
            return rc;
        }

        return NGX_HTTP_UPSTREAM_INVALID_HEADER;
    }

    return NGX_OK;
}


static ngx_int_t
ngx_http_proxy_filter_run_body_phase(ngx_http_request_t *r, ngx_chain_t **body,
    ngx_uint_t *ran)
{
    ngx_int_t                    rc;
    ngx_http_proxy_filter_ctx_t  ctx;

    ngx_memzero(&ctx, sizeof(ngx_http_proxy_filter_ctx_t));
    ctx.body = body;

    rc = ngx_http_proxy_filter_run_phase(r, NGX_HTTP_PROXY_BODY_FILTER,
                                         &ctx, ran);

    if (rc == NGX_OK) {
        return NGX_OK;
    }

    return NGX_ERROR;
}


ngx_int_t
ngx_http_proxy_filter_body_hook(ngx_http_request_t *r, ngx_chain_t **body)
{
    return ngx_http_proxy_filter_run_body_phase(r, body, NULL);
}


ngx_int_t
ngx_http_proxy_filter_event_pipe_body_hook(ngx_http_request_t *r,
    ngx_event_pipe_t *p, ngx_chain_t **body, ngx_buf_t *raw)
{
    ngx_int_t     rc;
    ngx_buf_t    *b, *next, *last;
    ngx_uint_t    ran;
    ngx_chain_t  *cl;

    rc = ngx_http_proxy_filter_run_body_phase(r, body, &ran);
    if (rc != NGX_OK || !ran || raw == NULL) {
        return rc;
    }

    /* Validate output chain before mutating the original shadow links. */

    for (cl = *body; cl != NULL; cl = cl->next) {
        if (cl->buf == NULL || cl->buf == raw) {
            return NGX_ERROR;
        }
    }

    /* Detach the original shadows, including any dropped by the filters. */

    for (b = raw->shadow; b != NULL && b != raw; b = next) {
        next = b->last_shadow ? NULL : b->shadow;
        b->shadow = NULL;
        b->last_shadow = 0;
    }

    raw->shadow = NULL;
    last = raw;

    /* Rebuild in output order.  Only the final shadow releases raw. */

    for (cl = *body; cl != NULL; cl = cl->next) {
        b = cl->buf;

        if (b->shadow != raw
            && (raw->start == NULL
                || (b->start != raw->start
                    && (b->pos == NULL || b->last <= b->pos
                        || (uintptr_t) b->pos < (uintptr_t) raw->start
                        || (uintptr_t) b->pos >= (uintptr_t) raw->end))))
        {
            continue;
        }

        if (b->start == NULL && raw->start != NULL) {
            b->start = raw->start;
            b->end = raw->end;
        }

        b->tag = p->tag;
        b->recycled = 1;
        b->last_shadow = 0;
        last->shadow = b;
        last = b;
    }

    if (last == raw) {
        return ngx_event_pipe_add_free_buf(p, raw);
    }

    last->shadow = raw;
    last->last_shadow = 1;

    return NGX_OK;
}


void
ngx_http_proxy_filter_finalize_hook(ngx_http_request_t *r, ngx_int_t rc)
{
    ngx_uint_t                            phase;
    ngx_http_proxy_filter_ctx_t           ctx;
    ngx_http_proxy_filter_main_conf_t    *pmcf;
    ngx_http_proxy_filter_request_ctx_t  *rctx;

    phase = NGX_HTTP_PROXY_FINALIZE_REQUEST_FILTER;

    pmcf = ngx_http_get_module_main_conf(r, ngx_http_proxy_filter_module);
    if (pmcf == NULL || pmcf->phases[phase].nelts == 0) {
        return;
    }

    rctx = ngx_http_get_module_ctx(r, ngx_http_proxy_filter_module);

    if (rctx != NULL && rctx->finalized) {
        return;
    }

    if (rctx == NULL) {
        rctx = ngx_pcalloc(r->pool,
                           sizeof(ngx_http_proxy_filter_request_ctx_t));
        if (rctx == NULL) {
            return;
        }

        ngx_http_set_ctx(r, rctx, ngx_http_proxy_filter_module);
    }

    rctx->finalized = 1;

    ngx_memzero(&ctx, sizeof(ngx_http_proxy_filter_ctx_t));
    ctx.rc = rc;

    (void) ngx_http_proxy_filter_run_phase(r, phase, &ctx, NULL);
}


void
ngx_http_proxy_filter_update_chain_last(ngx_chain_t **chain,
    ngx_chain_t ***last)
{
    while (*chain) {
        chain = &(*chain)->next;
    }

    *last = chain;
}
