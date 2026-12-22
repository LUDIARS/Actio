#pragma once
// The manifest Corpus reads to draw the task panel. Same document as src/corpus.ts.
namespace actio::platform {
inline constexpr const char* corpus_manifest = R"json(
{
  "service": "actio",
  "displayName": "Actio タスク管理",
  "version": "1.0.0",
  "corpusApi": 2,
  "health": "/api/health",
  "auth": "cernere-project-token",
  "cernereProjectKey": "actio",
  "data": [
    {
      "id": "tasks",
      "path": "/api/tasks",
      "scope": "local",
      "title": "タスク"
    },
    {
      "id": "task",
      "path": "/api/tasks/:id",
      "scope": "local",
      "title": "タスク (個別)"
    }
  ],
  "panels": [
    {
      "id": "tasks",
      "kind": "declarative",
      "title": "タスク",
      "icon": "✓",
      "ui": {
        "descriptorVersion": 1,
        "title": "タスク",
        "sections": [
          {
            "title": "新規タスク",
            "components": [
              {
                "type": "form",
                "submit": {
                  "dataId": "tasks",
                  "method": "POST",
                  "success": "タスクを作成しました"
                },
                "fields": [
                  {
                    "name": "title",
                    "label": "タイトル",
                    "input": "text",
                    "required": true,
                    "maxLength": 200
                  },
                  {
                    "name": "description",
                    "label": "詳細",
                    "input": "textarea"
                  },
                  {
                    "name": "priority",
                    "label": "優先度",
                    "input": "select",
                    "options": [
                      {
                        "label": "低",
                        "value": "low"
                      },
                      {
                        "label": "中",
                        "value": "medium"
                      },
                      {
                        "label": "高",
                        "value": "high"
                      }
                    ]
                  },
                  {
                    "name": "deadline",
                    "label": "期限",
                    "input": "datetime"
                  }
                ]
              }
            ]
          },
          {
            "title": "タスク一覧",
            "components": [
              {
                "type": "list",
                "dataSource": "tasks",
                "itemsPath": "tasks",
                "itemKey": "id",
                "empty": "タスクはありません",
                "item": {
                  "title": "{title}",
                  "subtitle": "{status} ・ 優先度 {priority}",
                  "body": "{description}",
                  "meta": "{deadline|datetime}",
                  "actions": [
                    {
                      "label": "削除",
                      "dataId": "task",
                      "method": "DELETE",
                      "params": {
                        "id": "{id}"
                      },
                      "confirm": "このタスクを削除しますか?",
                      "success": "削除しました"
                    }
                  ],
                  "edit": {
                    "dataId": "task",
                    "method": "PUT",
                    "params": {
                      "id": "{id}"
                    },
                    "success": "更新しました",
                    "fields": [
                      {
                        "name": "title",
                        "label": "タイトル",
                        "input": "text",
                        "required": true
                      },
                      {
                        "name": "description",
                        "label": "詳細",
                        "input": "textarea"
                      },
                      {
                        "name": "status",
                        "label": "状態",
                        "input": "select",
                        "options": [
                          {
                            "label": "未着手",
                            "value": "open"
                          },
                          {
                            "label": "進行中",
                            "value": "in_progress"
                          },
                          {
                            "label": "ブロック",
                            "value": "blocked"
                          },
                          {
                            "label": "完了",
                            "value": "done"
                          },
                          {
                            "label": "キャンセル",
                            "value": "cancelled"
                          }
                        ]
                      },
                      {
                        "name": "priority",
                        "label": "優先度",
                        "input": "select",
                        "options": [
                          {
                            "label": "低",
                            "value": "low"
                          },
                          {
                            "label": "中",
                            "value": "medium"
                          },
                          {
                            "label": "高",
                            "value": "high"
                          }
                        ]
                      },
                      {
                        "name": "deadline",
                        "label": "期限",
                        "input": "datetime"
                      }
                    ]
                  }
                }
              }
            ]
          }
        ]
      }
    }
  ]
}
)json";
}
