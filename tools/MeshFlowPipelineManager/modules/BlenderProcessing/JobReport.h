#pragma once
#include "BlenderJobStore.h"
#include <QJsonObject>
#include <QString>

// MeshFlow's own report of a pipeline job, written into <pack>/batch_reports/meshflow/
// beside the toolkit's reports: what Blender reported, and an independent check that the
// files the start options ask for are in the pack. Two reports guard the pack status.
namespace MeshFlow::Blender {

// {schema, writer, job_id, pack, asset_name, state, started_at, finished_at,
//  elapsed_seconds, options, blender:{phase1, phase2}, timings, outputs:{...},
//  checks:[{name, ok, detail}], problems:[...], phases:{phase1, phase2}, verdict}
// verdict: "verified" only for a completed job whose every check passed, else "problems".
QJsonObject buildJobReport(const JobRecord& record);

// Writes the report of a terminal job once. Returns its path, empty when nothing was
// written (job not terminal, pack folder gone, or the file could not be saved).
QString writeJobReport(const JobRecord& record);

// The report of a job in a pack, empty when there is none.
QString jobReportPath(const QString& packRoot,const QString& jobId);
}
