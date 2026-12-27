/*
 * Test consumer for ngx_http_proxy_filter_module.
 */


#include <ngx_config.h>
#include <ngx_core.h>
#include <ngx_http.h>
#include <ngx_http_proxy_filter_module.h>


typedef struct {
    ngx_flag_t  enabled;
    ngx_uint_t  access_status;
    ngx_str_t   uri;
    ngx_str_t   method;
    ngx_flag_t  stop;
    ngx_flag_t  skip_request;
    ngx_flag_t  post_request;
    ngx_flag_t  response_header;
    ngx_flag_t  inspect_headers;
    ngx_flag_t  inspect_multi;
    ngx_flag_t  body_uppercase;
    ngx_str_t   body_mode;
    ngx_flag_t  finalize;
} ngx_http_proxy_filter_test_loc_conf_t;


static ngx_int_t ngx_http_proxy_filter_test_init(ngx_conf_t *cf);
static void *ngx_http_proxy_filter_test_create_loc_conf(ngx_conf_t *cf);
static char *ngx_http_proxy_filter_test_merge_loc_conf(ngx_conf_t *cf,
    void *parent, void *child);

static ngx_int_t ngx_http_proxy_filter_test_access(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_request_first(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_request_second(
    ngx_http_request_t *r, ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_post_request(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_header_seed(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_header(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
#if (NGX_HAVE_HTTP_UPSTREAM_CREATE_NEXT)
static ngx_int_t ngx_http_proxy_filter_test_continue(ngx_http_request_t *r);
#endif
static ngx_int_t ngx_http_proxy_filter_test_body(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_finalize(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx);
static ngx_int_t ngx_http_proxy_filter_test_add_header(ngx_http_request_t *r,
    ngx_list_t *headers, ngx_str_t *key, ngx_str_t *value);


static ngx_str_t  ngx_http_proxy_filter_test_first_name =
    ngx_string("X-Proxy-Filter-First");
static ngx_str_t  ngx_http_proxy_filter_test_second_name =
    ngx_string("X-Proxy-Filter-Second");
static ngx_str_t  ngx_http_proxy_filter_test_host_name =
    ngx_string("X-Proxy-Filter-Host");
static ngx_str_t  ngx_http_proxy_filter_test_uri_name =
    ngx_string("X-Proxy-Filter-Original-Uri");
static ngx_str_t  ngx_http_proxy_filter_test_post_name =
    ngx_string("X-Proxy-Filter-Post");
static ngx_str_t  ngx_http_proxy_filter_test_response_name =
    ngx_string("X-Proxy-Filter-Response");
static ngx_str_t  ngx_http_proxy_filter_test_indexed_name =
    ngx_string("X-Proxy-Filter-Indexed");
static ngx_str_t  ngx_http_proxy_filter_test_multi_name =
    ngx_string("X-Proxy-Filter-Multi");
static ngx_str_t  ngx_http_proxy_filter_test_conn_name =
    ngx_string("Connection");
static ngx_str_t  ngx_http_proxy_filter_test_conn_close =
    ngx_string("close");
static ngx_str_t  ngx_http_proxy_filter_test_conn_other =
    ngx_string("x-other");
static ngx_str_t  ngx_http_proxy_filter_test_etag_name =
    ngx_string("ETag");
static ngx_str_t  ngx_http_proxy_filter_test_etag_first =
    ngx_string("\"first\"");
static ngx_str_t  ngx_http_proxy_filter_test_etag_second =
    ngx_string("\"second\"");
static ngx_str_t  ngx_http_proxy_filter_test_one = ngx_string("1");
static ngx_str_t  ngx_http_proxy_filter_test_set = ngx_string("set");


static ngx_command_t  ngx_http_proxy_filter_test_commands[] = {

    { ngx_string("proxy_filter_test"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, enabled),
      NULL },

    { ngx_string("proxy_filter_test_access_status"),
      NGX_HTTP_LOC_CONF|NGX_CONF_TAKE1,
      ngx_conf_set_num_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, access_status),
      NULL },

    { ngx_string("proxy_filter_test_uri"),
      NGX_HTTP_LOC_CONF|NGX_CONF_TAKE1,
      ngx_conf_set_str_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, uri),
      NULL },

    { ngx_string("proxy_filter_test_method"),
      NGX_HTTP_LOC_CONF|NGX_CONF_TAKE1,
      ngx_conf_set_str_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, method),
      NULL },

    { ngx_string("proxy_filter_test_stop"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, stop),
      NULL },

    { ngx_string("proxy_filter_test_skip_request"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, skip_request),
      NULL },

    { ngx_string("proxy_filter_test_post_request"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, post_request),
      NULL },

    { ngx_string("proxy_filter_test_response_header"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, response_header),
      NULL },

    { ngx_string("proxy_filter_test_inspect_headers"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, inspect_headers),
      NULL },

    { ngx_string("proxy_filter_test_inspect_multi"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, inspect_multi),
      NULL },

    { ngx_string("proxy_filter_test_body_uppercase"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, body_uppercase),
      NULL },

    { ngx_string("proxy_filter_test_body_mode"),
      NGX_HTTP_LOC_CONF|NGX_CONF_TAKE1,
      ngx_conf_set_str_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, body_mode),
      NULL },

    { ngx_string("proxy_filter_test_finalize"),
      NGX_HTTP_LOC_CONF|NGX_CONF_FLAG,
      ngx_conf_set_flag_slot,
      NGX_HTTP_LOC_CONF_OFFSET,
      offsetof(ngx_http_proxy_filter_test_loc_conf_t, finalize),
      NULL },

      ngx_null_command
};


static ngx_http_module_t  ngx_http_proxy_filter_test_module_ctx = {
    NULL,                                           /* preconfiguration */
    ngx_http_proxy_filter_test_init,                /* postconfiguration */

    NULL,                                           /* create main conf */
    NULL,                                           /* init main conf */

    NULL,                                           /* create server conf */
    NULL,                                           /* merge server conf */

    ngx_http_proxy_filter_test_create_loc_conf,     /* create location conf */
    ngx_http_proxy_filter_test_merge_loc_conf       /* merge location conf */
};


ngx_module_t  ngx_http_proxy_filter_test_module = {
    NGX_MODULE_V1,
    &ngx_http_proxy_filter_test_module_ctx,         /* module context */
    ngx_http_proxy_filter_test_commands,            /* module directives */
    NGX_HTTP_MODULE,                                /* module type */
    NULL,                                           /* init master */
    NULL,                                           /* init module */
    NULL,                                           /* init process */
    NULL,                                           /* init thread */
    NULL,                                           /* exit thread */
    NULL,                                           /* exit process */
    NULL,                                           /* exit master */
    NGX_MODULE_V1_PADDING
};


static ngx_int_t
ngx_http_proxy_filter_test_access(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || ptcf->access_status == 0) {
        return NGX_DECLINED;
    }

    return ptcf->access_status;
}


static ngx_int_t
ngx_http_proxy_filter_test_request_first(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || ptcf->skip_request) {
        return NGX_DECLINED;
    }

    if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_first_name,
            &ngx_http_proxy_filter_test_one)
        != NGX_OK)
    {
        return NGX_ERROR;
    }

    return NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_request_second(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    ngx_str_t                              *host, *uri;
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || ptcf->skip_request) {
        return NGX_DECLINED;
    }

    if (ngx_http_proxy_filter_get_host(r, ctx, &host) != NGX_OK
        || ngx_http_proxy_filter_get_uri(r, ctx, &uri) != NGX_OK)
    {
        return NGX_ERROR;
    }

    if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_second_name,
            &ngx_http_proxy_filter_test_one)
        != NGX_OK
        || ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_host_name, host)
           != NGX_OK
        || ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_uri_name, uri)
           != NGX_OK)
    {
        return NGX_ERROR;
    }

    if (ptcf->uri.len
        && ngx_http_proxy_filter_set_uri(r, ctx, &ptcf->uri) != NGX_OK)
    {
        return NGX_ERROR;
    }

    if (ptcf->method.len
        && ngx_http_proxy_filter_set_method(r, ctx, &ptcf->method) != NGX_OK)
    {
        return NGX_ERROR;
    }

    return ptcf->stop ? NGX_OK : NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_post_request(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    u_char                                 *p;
    ngx_str_t                              *host, *uri, *method, val;
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || !ptcf->post_request) {
        return NGX_DECLINED;
    }

    if (ngx_http_proxy_filter_get_host(r, ctx, &host) != NGX_OK
        || ngx_http_proxy_filter_get_uri(r, ctx, &uri) != NGX_OK
        || ngx_http_proxy_filter_get_method(r, ctx, &method) != NGX_OK)
    {
        return NGX_ERROR;
    }

    if (ngx_http_proxy_filter_set_uri(r, ctx, uri) != NGX_ERROR
        || ngx_http_proxy_filter_set_method(r, ctx, method) != NGX_ERROR)
    {
        return NGX_ERROR;
    }

    val.len = method->len + 1 + host->len + 1 + uri->len;
    val.data = ngx_pnalloc(r->pool, val.len);
    if (val.data == NULL) {
        return NGX_ERROR;
    }

    p = ngx_cpymem(val.data, method->data, method->len);
    *p++ = '|';
    p = ngx_cpymem(p, host->data, host->len);
    *p++ = '|';
    ngx_memcpy(p, uri->data, uri->len);

    if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_post_name, &val)
        != NGX_OK)
    {
        return NGX_ERROR;
    }

    return NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_header_seed(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || !ptcf->inspect_multi) {
        return NGX_DECLINED;
    }

    if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_conn_name,
            &ngx_http_proxy_filter_test_conn_close)
        != NGX_OK
        || ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_conn_name,
            &ngx_http_proxy_filter_test_conn_other)
           != NGX_OK
        || ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_etag_name,
            &ngx_http_proxy_filter_test_etag_first)
           != NGX_OK
        || ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_etag_name,
            &ngx_http_proxy_filter_test_etag_second)
           != NGX_OK)
    {
        return NGX_ERROR;
    }

    return NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_header(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    u_char                                 *p;
    ngx_str_t                              *uri, *method, val;
    ngx_table_elt_t                        *ct, *sc, *wa, *et;
#if (NGX_HAVE_HTTP_UPSTREAM_CREATE_NEXT)
    ngx_http_proxy_ctx_t                   *pctx;
#endif
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled) {
        return NGX_DECLINED;
    }

    if (ptcf->inspect_headers) {
        ct = ctx->headers_in->content_type;
        sc = ctx->headers_in->set_cookie;

        if (ct == NULL || sc == NULL
            || ngx_http_proxy_filter_get_uri(r, ctx, &uri) != NGX_OK
            || ngx_http_proxy_filter_get_method(r, ctx, &method) != NGX_OK)
        {
            return NGX_ERROR;
        }

        val.len = ct->value.len + 1 + sc->value.len + 1
                  + method->len + 1 + uri->len;
        val.data = ngx_pnalloc(r->pool, val.len);
        if (val.data == NULL) {
            return NGX_ERROR;
        }

        p = ngx_cpymem(val.data, ct->value.data, ct->value.len);
        *p++ = '|';
        p = ngx_cpymem(p, sc->value.data, sc->value.len);
        *p++ = '|';
        p = ngx_cpymem(p, method->data, method->len);
        *p++ = '|';
        ngx_memcpy(p, uri->data, uri->len);

        if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
                &ngx_http_proxy_filter_test_indexed_name, &val)
            != NGX_OK)
        {
            return NGX_ERROR;
        }
    }

    if (ptcf->inspect_multi) {
        wa = ctx->headers_in->www_authenticate;
        sc = ctx->headers_in->set_cookie;
        et = ctx->headers_in->etag;

        if (wa == NULL || wa->next == NULL
            || sc == NULL || sc->next == NULL
            || et == NULL
            || !ctx->headers_in->connection_close)
        {
            return NGX_ERROR;
        }

        val.len = wa->value.len + 1 + wa->next->value.len + 1
                  + sc->value.len + 1 + sc->next->value.len + 1
                  + et->value.len + 2;
        val.data = ngx_pnalloc(r->pool, val.len);
        if (val.data == NULL) {
            return NGX_ERROR;
        }

        p = ngx_cpymem(val.data, wa->value.data, wa->value.len);
        *p++ = ',';
        p = ngx_cpymem(p, wa->next->value.data, wa->next->value.len);
        *p++ = '|';
        p = ngx_cpymem(p, sc->value.data, sc->value.len);
        *p++ = ',';
        p = ngx_cpymem(p, sc->next->value.data, sc->next->value.len);
        *p++ = '|';
        p = ngx_cpymem(p, et->value.data, et->value.len);
        *p++ = '|';
        *p++ = '1';

        if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
                &ngx_http_proxy_filter_test_multi_name, &val)
            != NGX_OK)
        {
            return NGX_ERROR;
        }
    }

    if (ptcf->body_mode.len
        && ((ptcf->body_mode.len == sizeof("replace") - 1
             && ngx_strncmp(ptcf->body_mode.data, "replace", 7) == 0)
            || (ptcf->body_mode.len == sizeof("drop") - 1
                && ngx_strncmp(ptcf->body_mode.data, "drop", 4) == 0)))
    {
        if (ctx->headers_in->content_length != NULL) {
            ctx->headers_in->content_length->hash = 0;
        }
    }

    if (!ptcf->response_header) {
        return NGX_DECLINED;
    }

#if (NGX_HAVE_HTTP_UPSTREAM_CREATE_NEXT)
    if (ctx->headers_in->status_n == NGX_HTTP_TEMPORARY_REDIRECT
        && r->upstream->output.tag == (ngx_buf_tag_t) &ngx_http_proxy_module
        && !r->upstream->continuation)
    {
        pctx = ngx_http_get_module_ctx(r, ngx_http_proxy_module);
        pctx->process_response = ngx_http_proxy_filter_test_continue;
    }
#endif

    if (ngx_http_proxy_filter_test_add_header(r, ctx->headers,
            &ngx_http_proxy_filter_test_response_name,
            &ngx_http_proxy_filter_test_set)
        != NGX_OK)
    {
        return NGX_ERROR;
    }

    return NGX_DECLINED;
}


#if (NGX_HAVE_HTTP_UPSTREAM_CREATE_NEXT)

static ngx_int_t
ngx_http_proxy_filter_test_continue(ngx_http_request_t *r)
{
    ngx_int_t             rc;
    ngx_http_upstream_t  *u;

    u = r->upstream;
    rc = ngx_http_proxy_create_next(r);
    if (rc != NGX_OK) {
        if (u->cleanup != NULL) {
            return rc;
        }

        ngx_http_finalize_request(r, rc);
        return NGX_DONE;
    }

    ngx_http_upstream_init(r);

    return NGX_DONE;
}

#endif


static ngx_int_t
ngx_http_proxy_filter_test_body(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    u_char                                 *p;
    size_t                                  len, half;
    ngx_buf_t                              *b, *b1, *b2;
    ngx_chain_t                            *cl, *cl1, *cl2;
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled) {
        return NGX_DECLINED;
    }

    if (ptcf->body_mode.len == sizeof("replace") - 1
        && ngx_strncmp(ptcf->body_mode.data, "replace", 7) == 0)
    {
        b = ngx_create_temp_buf(r->pool, sizeof("REPLACED") - 1);
        if (b == NULL) {
            return NGX_ERROR;
        }

        b->last = ngx_cpymem(b->pos, "REPLACED", sizeof("REPLACED") - 1);
        b->memory = 1;

        cl = ngx_alloc_chain_link(r->pool);
        if (cl == NULL) {
            return NGX_ERROR;
        }

        cl->buf = b;
        cl->next = NULL;
        *ctx->body = cl;

        return NGX_DECLINED;
    }

    if (ptcf->body_mode.len == sizeof("drop") - 1
        && ngx_strncmp(ptcf->body_mode.data, "drop", 4) == 0)
    {
        *ctx->body = NULL;
        return NGX_DECLINED;
    }

    if (ptcf->body_mode.len == sizeof("split") - 1
        && ngx_strncmp(ptcf->body_mode.data, "split", 5) == 0)
    {
        cl = *ctx->body;
        if (cl == NULL || cl->buf == NULL || !ngx_buf_in_memory(cl->buf)) {
            return NGX_DECLINED;
        }

        b = cl->buf;
        len = b->last - b->pos;
        if (len < 2) {
            return NGX_DECLINED;
        }

        half = len / 2;

        b1 = ngx_calloc_buf(r->pool);
        b2 = ngx_calloc_buf(r->pool);
        cl1 = ngx_alloc_chain_link(r->pool);
        cl2 = ngx_alloc_chain_link(r->pool);
        if (b1 == NULL || b2 == NULL || cl1 == NULL || cl2 == NULL) {
            return NGX_ERROR;
        }

        /* Reverse the two slices while still pointing into the raw buffer. */

        b1->pos = b->pos + half;
        b1->last = b->last;
        b1->temporary = 1;

        b2->pos = b->pos;
        b2->last = b->pos + half;
        b2->temporary = 1;

        cl1->buf = b1;
        cl1->next = cl2;
        cl2->buf = b2;
        cl2->next = cl->next;
        *ctx->body = cl1;

        return NGX_DECLINED;
    }

    if (!ptcf->body_uppercase) {
        return NGX_DECLINED;
    }

    for (cl = *ctx->body; cl; cl = cl->next) {
        b = cl->buf;

        if (b == NULL || !ngx_buf_in_memory(b)) {
            continue;
        }

        for (p = b->pos; p < b->last; p++) {
            *p = ngx_toupper(*p);
        }
    }

    return NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_finalize(ngx_http_request_t *r,
    ngx_http_proxy_filter_ctx_t *ctx)
{
    ngx_http_proxy_filter_test_loc_conf_t  *ptcf;

    ptcf = ngx_http_get_module_loc_conf(r,
                                        ngx_http_proxy_filter_test_module);

    if (!ptcf->enabled || !ptcf->finalize) {
        return NGX_DECLINED;
    }

    ngx_log_error(NGX_LOG_NOTICE, r->connection->log, 0,
                  "proxy filter test finalized: %V %i", &r->uri, ctx->rc);

    return NGX_DECLINED;
}


static ngx_int_t
ngx_http_proxy_filter_test_add_header(ngx_http_request_t *r,
    ngx_list_t *headers, ngx_str_t *key, ngx_str_t *value)
{
    ngx_table_elt_t  *h;

    h = ngx_list_push(headers);
    if (h == NULL) {
        return NGX_ERROR;
    }

    ngx_memzero(h, sizeof(ngx_table_elt_t));

    h->hash = ngx_hash_key_lc(key->data, key->len);
    h->key = *key;
    h->value = *value;

    h->lowcase_key = ngx_pnalloc(r->pool, key->len);
    if (h->lowcase_key == NULL) {
        h->hash = 0;
        return NGX_ERROR;
    }

    ngx_strlow(h->lowcase_key, key->data, key->len);

    return NGX_OK;
}


static void *
ngx_http_proxy_filter_test_create_loc_conf(ngx_conf_t *cf)
{
    ngx_http_proxy_filter_test_loc_conf_t  *conf;

    conf = ngx_pcalloc(cf->pool,
                       sizeof(ngx_http_proxy_filter_test_loc_conf_t));
    if (conf == NULL) {
        return NULL;
    }

    conf->enabled = NGX_CONF_UNSET;
    conf->access_status = NGX_CONF_UNSET_UINT;
    conf->stop = NGX_CONF_UNSET;
    conf->skip_request = NGX_CONF_UNSET;
    conf->post_request = NGX_CONF_UNSET;
    conf->response_header = NGX_CONF_UNSET;
    conf->inspect_headers = NGX_CONF_UNSET;
    conf->inspect_multi = NGX_CONF_UNSET;
    conf->body_uppercase = NGX_CONF_UNSET;
    conf->finalize = NGX_CONF_UNSET;

    return conf;
}


static char *
ngx_http_proxy_filter_test_merge_loc_conf(ngx_conf_t *cf, void *parent,
    void *child)
{
    ngx_http_proxy_filter_test_loc_conf_t *prev = parent;
    ngx_http_proxy_filter_test_loc_conf_t *conf = child;

    ngx_conf_merge_value(conf->enabled, prev->enabled, 0);
    ngx_conf_merge_uint_value(conf->access_status, prev->access_status, 0);
    ngx_conf_merge_str_value(conf->uri, prev->uri, "");
    ngx_conf_merge_str_value(conf->method, prev->method, "");
    ngx_conf_merge_value(conf->stop, prev->stop, 0);
    ngx_conf_merge_value(conf->skip_request, prev->skip_request, 0);
    ngx_conf_merge_value(conf->post_request, prev->post_request, 0);
    ngx_conf_merge_value(conf->response_header, prev->response_header, 0);
    ngx_conf_merge_value(conf->inspect_headers, prev->inspect_headers, 0);
    ngx_conf_merge_value(conf->inspect_multi, prev->inspect_multi, 0);
    ngx_conf_merge_value(conf->body_uppercase, prev->body_uppercase, 0);
    ngx_conf_merge_str_value(conf->body_mode, prev->body_mode, "");
    ngx_conf_merge_value(conf->finalize, prev->finalize, 0);

    return NGX_CONF_OK;
}


static ngx_int_t
ngx_http_proxy_filter_test_init(ngx_conf_t *cf)
{
    ngx_http_proxy_filter_pt           *h;
    ngx_http_proxy_filter_main_conf_t  *pmcf;

    pmcf = ngx_http_conf_get_module_main_conf(cf,
                                              ngx_http_proxy_filter_module);
    if (pmcf == NULL) {
        return NGX_ERROR;
    }

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_ACCESS_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_access;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_REQUEST_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_request_first;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_REQUEST_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_request_second;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_POST_REQUEST_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_post_request;

    /* Reverse order: header_seed runs before header. */

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_HEADER_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_header;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_HEADER_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_header_seed;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_BODY_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_body;

    h = ngx_array_push(&pmcf->phases[NGX_HTTP_PROXY_FINALIZE_REQUEST_FILTER]);
    if (h == NULL) {
        return NGX_ERROR;
    }
    *h = ngx_http_proxy_filter_test_finalize;

    return NGX_OK;
}
