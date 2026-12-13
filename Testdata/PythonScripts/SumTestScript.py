#@ Port : {"type": "in", "name": "DataInput1", "label" : "Data Input 1"}
#@ Port : {"type": "in", "name": "DataInput2", "label" : "Data Input 2"}
#@ Port : {"type": "out", "name": "DataOutput", "label" : "Data Output"}

import OpenTwin 
import json

def __main__(this):
    portData = OpenTwin.GetPortData("DataInput1")
    portDatasetInfos = OpenTwin.GetDatasetInfosForPort("DataInput1")
    
    newSeriesName = "SumSeries"
    matchFinder = OpenTwin.MatchFinder()
    matchFinder.setSearchPort("DataInput2")
    if not portDatasetInfos:
        raise ValueError("DataInput1 has no dataset metadata.")
    datasetInfo = portDatasetInfos[0]
    matchFinder.setDatasetInfo(datasetInfo)

    portDataObjects = json.loads(portData)
    newData = []
    for data in portDataObjects:
        matchingDatapoint = matchFinder.getMatchingDataPoint(data)
        if matchingDatapoint is not None:
            newDataPoint = data.copy()
            newDataPoint["Series"] = newSeriesName
            newDataPoint["Values"] = data["Values"] + matchingDatapoint["Values"] + 1
            newData.append(newDataPoint)
        else:
            print("no match")
    
    if not newData:
        raise ValueError("No matching datapoints found on DataInput2.")

    OpenTwin.CreateCurveDataset(json.dumps(newData), datasetInfo, newSeriesName, "DataOutput")
    
    
    
