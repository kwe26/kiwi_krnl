#pragma once
typedef WCHAR OLECHAR, *LPOLESTR, *POLESTR;
typedef const OLECHAR *LPCOLESTR, *PCOLESTR;
typedef struct IUnknown IUnknown;
typedef struct IStream IStream, *LPSTREAM;
typedef struct IStorage IStorage, *LPSTORAGE;
typedef struct IMalloc IMalloc, *LPMALLOC;
typedef struct IBindCtx IBindCtx, *LPBC;
typedef struct IMoniker IMoniker, *LPMONIKER;
typedef struct IDataObject IDataObject, *LPDATAOBJECT;
typedef struct IActivationFilter IActivationFilter;
typedef struct IAgileReference IAgileReference;
typedef int APTTYPE;
typedef int APTTYPEQUALIFIER;
typedef struct _COSERVERINFO { DWORD dwReserved1; LPWSTR pwszName; void *pAuthInfo; DWORD dwReserved2; } COSERVERINFO;
typedef struct tagMULTI_QI { const IID *pIID; IUnknown *pItf; HRESULT hr; } MULTI_QI;
typedef struct tagSTATSTG { LPOLESTR pwcsName; DWORD type; ULARGE_INTEGER cbSize; FILETIME mtime, ctime, atime; DWORD grfMode, grfLocksSupported; CLSID clsid; DWORD grfStateBits, reserved; } STATSTG;
typedef struct tagSTGMEDIUM { DWORD tymed; union { HBITMAP hBitmap; HGLOBAL hGlobal; LPWSTR lpszFileName; IStream *pstm; IStorage *pstg; }; IUnknown *pUnkForRelease; } STGMEDIUM, *LPSTGMEDIUM;
typedef struct tagFORMATETC { WORD cfFormat; void *ptd; DWORD dwAspect; LONG lindex; DWORD tymed; } FORMATETC, *LPFORMATETC;
typedef struct _PROPERTYKEY { GUID fmtid; DWORD pid; } PROPERTYKEY;
typedef struct tagPROPVARIANT { WORD vt, wReserved1, wReserved2, wReserved3; union { LONG lVal; ULONG ulVal; LPSTR pszVal; LPWSTR pwszVal; }; } PROPVARIANT;
typedef void *BIND_OPTS, *LPBIND_OPTS;

typedef IUnknown *LPUNKNOWN;
typedef struct IMallocSpy IMallocSpy, *LPMALLOCSPY;
typedef struct ISurrogate ISurrogate, *LPSURROGATE;
typedef struct IMarshal IMarshal, *LPMARSHAL;
typedef struct ILockBytes ILockBytes, *LPLOCKBYTES;
typedef struct IAdviseSink IAdviseSink, *LPADVISESINK;
typedef struct IEnumSTATSTG IEnumSTATSTG, *LPENUMSTATSTG;
typedef struct IEnumFORMATETC IEnumFORMATETC, *LPENUMFORMATETC;
typedef struct IInitializeSpy IInitializeSpy, *LPINITIALIZESPY;
typedef struct IMessageFilter IMessageFilter, *LPMESSAGEFILTER;
typedef struct IChannelHook IChannelHook;

typedef struct tagSOLE_AUTHENTICATION_SERVICE { DWORD dwAuthnSvc, dwAuthzSvc; OLECHAR *pPrincipalName; HRESULT hr; } SOLE_AUTHENTICATION_SERVICE;
typedef struct tagSOLE_AUTHENTICATION_LIST { DWORD cAuthInfo; void *aAuthInfo; } SOLE_AUTHENTICATION_LIST;

typedef void *LPDATAADVISEHOLDER, *LPRUNNINGOBJECTTABLE, *LPOLECACHE, *LPPERSISTSTORAGE;
typedef OLECHAR **SNB;
typedef OLECHAR *BSTR;
